#include "storage.hpp"
#include "assets.hpp"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <array>
#include <cerrno>
#include <fcntl.h>
#include <limits>
#include <optional>
#include <set>
#include <stdexcept>
#include <sys/file.h>
#include <sys/stat.h>
#include <system_error>
#include <tuple>
#include <unistd.h>

namespace flashcard {
namespace {

namespace fs = std::filesystem;
using Json = nlohmann::json;
constexpr std::size_t max_deck_bytes = 2 * 1024 * 1024;
constexpr std::size_t max_state_bytes = 64 * 1024 * 1024;

class Descriptor {
public:
    explicit Descriptor(int fd) : fd_(fd) {}
    ~Descriptor() { if (fd_ >= 0) close(fd_); }
    Descriptor(const Descriptor&) = delete;
    Descriptor& operator=(const Descriptor&) = delete;
    int get() const { return fd_; }
    int release() {
        const int fd = fd_;
        fd_ = -1;
        return fd;
    }
private:
    int fd_;
};

[[noreturn]] void io_error(const std::string& message) {
    throw std::system_error(errno, std::generic_category(), message);
}

void sync_fd(int fd) {
    while (fsync(fd) != 0) {
        if (errno != EINTR) io_error("Couldn't sync to the card");
    }
}

void sync_directory(const fs::path& path) {
    const Descriptor dir(open(path.c_str(), O_RDONLY | O_DIRECTORY | O_CLOEXEC | O_NOFOLLOW));
    if (dir.get() < 0) io_error("Couldn't open the storage folder");
    sync_fd(dir.get());
}

void ensure_directory(const fs::path& path) {
    const auto status = fs::symlink_status(path);
    if (fs::is_directory(status)) return;
    if (fs::exists(status)) throw std::runtime_error("Expected a local folder at " + path.string());
    fs::create_directory(path);
    sync_directory(path.parent_path());
}

std::optional<std::string> read_file(const fs::path& path, std::size_t limit) {
    const Descriptor file(open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC | O_NOFOLLOW));
    if (file.get() < 0) {
        if (errno == ENOENT) return std::nullopt;
        io_error("Couldn't open " + path.filename().string());
    }
    struct stat status{};
    if (fstat(file.get(), &status) != 0) io_error("Couldn't read file information");
    if (!S_ISREG(status.st_mode)) throw std::runtime_error("Expected a regular file.");
    if (static_cast<std::uintmax_t>(status.st_size) > limit) throw std::runtime_error("File is too large.");

    std::string content;
    std::array<char, 8192> buffer;
    for (;;) {
        const auto bytes = read(file.get(), buffer.data(), buffer.size());
        if (bytes == 0) return content;
        if (bytes < 0) {
            if (errno == EINTR) continue;
            io_error("Couldn't read " + path.filename().string());
        }
        content.append(buffer.data(), static_cast<std::size_t>(bytes));
        if (content.size() > limit) throw std::runtime_error("File is too large.");
    }
}

void atomic_write(const fs::path& path, std::string_view content, bool replace = true) {
    const auto parent = path.parent_path();
    auto temporary_path = (parent / ".flashcardzero-XXXXXX").string();
    Descriptor file(mkostemp(temporary_path.data(), O_CLOEXEC));
    if (file.get() < 0) io_error("Couldn't create a temporary file");
    try {
        while (!content.empty()) {
            const auto bytes = write(file.get(), content.data(), content.size());
            if (bytes <= 0) {
                if (bytes < 0 && errno == EINTR) continue;
                if (bytes == 0) errno = EIO;
                io_error("Couldn't save to the card");
            }
            content.remove_prefix(static_cast<std::size_t>(bytes));
        }
        sync_fd(file.get());
        if (close(file.release()) != 0) io_error("Couldn't close the saved file");
        if (replace) {
            if (rename(temporary_path.c_str(), path.c_str()) != 0) io_error("Couldn't replace the saved file");
        } else {
            // A deck copied from another machine during setup always wins.
            if (link(temporary_path.c_str(), path.c_str()) != 0 && errno != EEXIST) {
                io_error("Couldn't install a starter deck");
            }
            unlink(temporary_path.c_str());
        }
        sync_directory(parent);
    } catch (...) {
        unlink(temporary_path.c_str());
        throw;
    }
}

Json read_json(const std::string& content) {
    auto json = Json::parse(content);
    if (!json.is_object() || json.at("version") != 1) throw std::runtime_error("Unknown file format.");
    return json;
}

std::uint64_t saved_integer(const Json& field, std::uint64_t min, std::uint64_t max) {
    if (!field.is_number_integer() || (!field.is_number_unsigned() && field.get<std::int64_t>() < 0)) {
        throw std::runtime_error("Invalid saved number.");
    }
    const auto value = field.get<std::uint64_t>();
    if (value < min || value > max) throw std::runtime_error("Saved number out of range.");
    return value;
}

fs::path state_filename(const fs::path& deck) {
    if (deck.extension() == ".csv") {
        const auto stem = deck.stem().string();
        if (!stem.empty() && stem.size() <= 250) return stem + ".json";
    } else {
        const auto name = deck.filename().string();
        // Keep alternate extension spellings separate from lowercase .csv files.
        if (name.size() <= 250) return fs::path(".variants") / (name + ".json");
    }
    throw std::runtime_error("Use a shorter CSV filename.");
}

const char* reveal_name(Reveal reveal) {
    switch (reveal) {
        case Reveal::space: return "space";
        case Reveal::enter: return "enter";
        default: return "both";
    }
}

} // namespace

Storage::Storage(const fs::path& home)
    : decks_(home / "decks"), state_(decks_ / ".state"), config_(home / ".config/flashcardzero") {
    if (!home.is_absolute() || !fs::is_directory(home)) throw std::runtime_error("Home folder is unavailable.");
    ensure_directory(decks_);
    ensure_directory(state_);
    ensure_directory(config_.parent_path());
    ensure_directory(config_);
    Descriptor lock(open((state_ / ".lock").c_str(), O_RDWR | O_CREAT | O_CLOEXEC | O_NOFOLLOW, 0600));
    if (lock.get() < 0) io_error("Couldn't open the deck lock");
    if (flock(lock.get(), LOCK_EX | LOCK_NB) != 0) {
        if (errno == EWOULDBLOCK) throw std::runtime_error("FlashcardZero is already open.");
        io_error("Couldn't lock the deck folder");
    }
    lock_ = lock.release();
}

Storage::~Storage() {
    close(lock_);
}

void Storage::install_starters() {
    const auto marker = state_ / "starter-install";
    const auto status = read_file(marker, 32);
    if (status == "done\n") return;
    if (!status) {
        for (const auto& entry : fs::directory_iterator(decks_)) {
            const auto name = entry.path().filename().string();
            if (name != ".state" && name.rfind(".flashcardzero-", 0) != 0) {
                atomic_write(marker, "done\n");
                return;
            }
        }
        atomic_write(marker, "pending\n");
    }
    atomic_write(decks_ / "cardputer_basics.csv", assets::basics_deck, false);
    atomic_write(decks_ / "morse_characters.csv", assets::morse_deck, false);
    atomic_write(marker, "done\n");
}

std::vector<DeckEntry> Storage::load_decks() const {
    std::vector<DeckEntry> entries;
    for (const auto& file : fs::directory_iterator(decks_)) {
        auto extension = file.path().extension().string();
        std::transform(extension.begin(), extension.end(), extension.begin(), [](unsigned char c) {
            return c >= 'A' && c <= 'Z' ? c + ('a' - 'A') : c;
        });
        if (extension != ".csv" || fs::is_directory(file.symlink_status())) continue;
        DeckEntry entry{file.path(), {}, {}, {}, {}};
        const auto name = entry.file.filename().string();
        entry.deck.name = valid_utf8(name) ? name : "Unnamed CSV";
        try {
            if (!valid_utf8(name)) throw std::runtime_error("Save the filename as UTF-8 text.");
            entry.state = load_state(entry.file);
            const auto content = read_file(entry.file, max_deck_bytes);
            if (!content) continue;
            entry.deck = parse_deck(name, *content, true);
            entry.csv = std::move(*content);
        } catch (const std::exception& e) {
            entry.error = e.what();
        }
        entries.push_back(std::move(entry));
    }
    std::sort(entries.begin(), entries.end(), [](const auto& a, const auto& b) { return a.file < b.file; });
    return entries;
}

namespace {

Session read_session(const Json& value) {
    Session session;
    session.graded = saved_integer(value.at("graded"), 0, session_limit);
    session.correct = saved_integer(value.at("correct"), 0, session.graded);
    session.suspended = saved_integer(value.at("suspended"), 0, session_limit - session.graded);
    session.closed = value.at("closed").get<bool>();
    return session;
}

CardState read_card(const Json& value, std::uint64_t sequence) {
    CardState card;
    card.ease = saved_integer(value.at("ease_percent"), 130, 350);
    card.interval = saved_integer(value.at("interval_days"), 0, maximum_interval);
    card.last_review = saved_integer(value.at("last_review"), 0, sequence);
    card.suspended = value.at("suspended").get<bool>();
    if (!value.at("introduced").is_null()) {
        card.introduced = parse_date(value.at("introduced").get<std::string>());
        card.due_day = parse_date(value.at("due_date").get<std::string>());
    }
    return card;
}

Json session_json(const Session& session) {
    return {{"graded", session.graded}, {"correct", session.correct},
            {"suspended", session.suspended}, {"closed", session.closed}};
}

Json card_json(const CardState& card) {
    return {{"ease_percent", card.ease}, {"interval_days", card.interval},
            {"due_date", card.introduced < 0 ? Json(nullptr) : Json(date_string(card.due_day))},
            {"introduced", card.introduced < 0 ? Json(nullptr) : Json(date_string(card.introduced))},
            {"last_review", card.last_review}, {"suspended", card.suspended}};
}

std::optional<GradeUndo> read_undo(const Json& value, const DeckState& state) {
    try {
        GradeUndo undo{value.at("card_id").get<std::string>(), {}, read_session(value.at("previous_session"))};
        undo.standalone_session = value.value("standalone_session", true);
        const auto card = state.cards.find(undo.card_id);
        if (card == state.cards.end() || state.review_sequence == 0 ||
            card->second.last_review != state.review_sequence) return std::nullopt;
        if (undo.standalone_session && (undo.previous_session.closed ||
            undo.previous_session.graded + 1 != state.session.graded ||
            undo.previous_session.suspended != state.session.suspended)) return std::nullopt;
        const auto& previous = value.at("previous_card");
        if (!previous.is_null()) undo.previous_card = read_card(previous, state.review_sequence - 1);
        return undo;
    } catch (const std::exception&) {
        // A damaged undo record should not prevent access to saved progress.
        return std::nullopt;
    }
}

DeckState read_state(const fs::path& path, const fs::path& relative) {
    if (relative.has_parent_path() && !fs::is_directory(fs::symlink_status(path.parent_path()))) return {};
    const auto data = read_file(path, max_state_bytes);
    if (!data) return {};
    try {
        const auto json = read_json(*data);
        DeckState state;
        state.review_sequence = saved_integer(json.at("review_sequence"), 0,
                                              std::numeric_limits<std::uint64_t>::max() - 1);
        state.session = read_session(json.at("session"));
        const auto& cards = json.at("cards");
        if (!cards.is_object()) throw std::runtime_error("Expected a card map.");
        for (auto card = cards.begin(); card != cards.end(); ++card) {
            state.cards.emplace(card.key(), read_card(card.value(), state.review_sequence));
        }
        if (const auto record = json.find("last_grade"); record != json.end()) state.last_grade = read_undo(*record, state);
        if (const auto history = json.find("history"); history != json.end()) {
            if (!history->is_array()) throw std::runtime_error("Invalid review history.");
            std::uint64_t last_sequence = 0;
            for (const auto& value : *history) {
                last_sequence = saved_integer(value.at("sequence"), last_sequence + 1, state.review_sequence);
                state.history.push_back({parse_date(value.at("date").get<std::string>()),
                    value.at("deck_file").get<std::string>(), value.at("deck").get<std::string>(),
                    value.at("front").get<std::string>(), static_cast<Grade>(saved_integer(value.at("grade"), 1, 4)),
                    last_sequence});
            }
        }
        return state;
    } catch (const std::exception&) {
        throw std::runtime_error("Progress file is unreadable. Check ~/decks/.state/" + relative.string() + ".");
    }
}

} // namespace

DeckState Storage::load_state(const fs::path& deck) const {
    const auto relative = state_filename(deck);
    return read_state(state_ / relative, relative);
}

std::map<int, int> Storage::unlisted_introductions(const std::vector<DeckEntry>& decks) const {
    std::set<fs::path> listed;
    for (const auto& deck : decks) {
        try {
            listed.insert(state_filename(deck.file));
        } catch (const std::runtime_error&) {
            // A CSV filename that cannot have a state file has no saved introductions.
        }
    }
    std::map<int, int> counts;
    for (const auto& folder : {state_, state_ / ".variants"}) {
        if (!fs::is_directory(fs::symlink_status(folder))) continue;
        for (const auto& entry : fs::directory_iterator(folder)) {
            const auto relative = entry.path().lexically_relative(state_);
            if (relative.extension() != ".json" || listed.count(relative) ||
                !fs::is_regular_file(entry.symlink_status())) continue;
            // Someone may have moved the CSV aside without removing its study history.
            try {
                for (const auto& card : read_state(entry.path(), relative).cards) {
                    if (card.second.introduced >= 0) ++counts[card.second.introduced];
                }
            } catch (const std::exception&) {
                // An unreadable file has no verifiable introductions to count.
            }
        }
    }
    return counts;
}

void Storage::save_state(const fs::path& deck, const DeckState& state) const {
    Json cards = Json::object();
    for (const auto& [id, value] : state.cards) {
        cards[id] = card_json(value);
    }
    Json json = {{"version", 1}, {"cards", std::move(cards)}, {"review_sequence", state.review_sequence},
                 {"session", session_json(state.session)}};
    if (state.last_grade) {
        const auto& undo = *state.last_grade;
        json["last_grade"] = {{"card_id", undo.card_id},
                              {"previous_card", undo.previous_card ? card_json(*undo.previous_card) : Json(nullptr)},
                              {"previous_session", session_json(undo.previous_session)},
                              {"standalone_session", undo.standalone_session}};
    }
    if (!state.history.empty()) {
        auto& history = json["history"] = Json::array();
        for (const auto& event : state.history) {
            history.push_back({{"date", date_string(event.day)}, {"deck_file", event.deck_file},
                               {"deck", event.deck_name}, {"front", event.front},
                               {"grade", static_cast<int>(event.grade)}, {"sequence", event.sequence}});
        }
    }
    auto text = json.dump(2) + '\n';
    if (text.size() > max_state_bytes) throw std::runtime_error("Progress file is too large to save.");
    const auto path = state_ / state_filename(deck);
    if (path.parent_path() != state_) ensure_directory(path.parent_path());
    atomic_write(path, text);
}

std::vector<ReviewEvent> Storage::study_history() const {
    std::vector<ReviewEvent> history;
    for (const auto& folder : {state_, state_ / ".variants"}) {
        if (!fs::is_directory(fs::symlink_status(folder))) continue;
        for (const auto& entry : fs::directory_iterator(folder)) {
            const auto relative = entry.path().lexically_relative(state_);
            if (relative.extension() != ".json" || !fs::is_regular_file(entry.symlink_status())) continue;
            auto state = read_state(entry.path(), relative);
            for (auto& event : state.history) history.push_back(std::move(event));
        }
    }
    std::stable_sort(history.begin(), history.end(), [](const auto& a, const auto& b) {
        return std::tie(a.day, a.deck_file, a.sequence) < std::tie(b.day, b.deck_file, b.sequence);
    });
    return history;
}

void Storage::save_stats(const StudyActivity& activity) const {
    Json days = Json::object();
    for (const auto& [day, entries] : activity) {
        auto& decks = days[date_string(day)] = Json::object();
        for (const auto& [file, deck] : entries) {
            decks[file] = {{"deck", deck.name}, {"again", deck.grades[0]}, {"hard", deck.grades[1]},
                           {"good", deck.grades[2]}, {"easy", deck.grades[3]}};
        }
    }
    const Json stats = {{"version", 1}, {"days", std::move(days)}};
    atomic_write(config_ / "stats.json", stats.dump(2) + '\n');
}

std::size_t Storage::export_history() const {
    const auto history = study_history();
    std::string csv = "date,deck,front,grade\n";
    const auto quote = [&](std::string_view value) {
        csv += '"';
        for (const auto c : value) {
            if (c == '"') csv += '"';
            csv += c;
        }
        csv += '"';
    };
    for (const auto& event : history) {
        csv += date_string(event.day) + ',';
        quote(event.deck_name);
        csv += ',';
        quote(event.front);
        csv += ',' + std::to_string(static_cast<int>(event.grade)) + '\n';
    }
    const auto folder = decks_ / ".stats";
    ensure_directory(folder);
    atomic_write(folder / "export.csv", csv);
    return history.size();
}

void Storage::edit_deck(DeckEntry& entry, std::optional<std::size_t> row,
                        std::optional<CsvCardFields> replacement) const {
    if (entry.file.parent_path() != decks_) throw std::runtime_error("Deck must be in ~/decks/.");
    const auto current = read_file(entry.file, max_deck_bytes);
    if (!current || *current != entry.csv) throw std::runtime_error("Deck changed on disk. Reload it before editing.");
    if (replacement) {
        const auto original = std::find_if(entry.deck.cards.begin(), entry.deck.cards.end(), [&](const Card& card) {
            return row && *row == card.source_line && !card.reversed;
        });
        const bool changed = original == entry.deck.cards.end() ||
            original->front != replacement->front || original->back != replacement->back;
        if (changed && std::any_of(entry.deck.cards.begin(), entry.deck.cards.end(), [&](const Card& card) {
            return (!row || *row != card.source_line) && card.front == replacement->front && card.back == replacement->back;
        })) throw std::runtime_error("That question and answer already exist.");
    }
    auto text = rewrite_csv_card(*current, row, replacement);
    if (text.size() > max_deck_bytes) throw std::runtime_error("Deck is too large.");
    auto deck = parse_deck(entry.file.filename().string(), text, true);

    // A newly introduced pair needs a fresh schedule even if it was used in this file long ago.
    auto state = entry.state;
    bool reset = false;
    if (replacement) {
        for (const auto& card : deck.cards) {
            if (!state.cards.count(card.id)) continue;
            const auto same = std::find_if(entry.deck.cards.begin(), entry.deck.cards.end(), [&](const Card& old) {
                return old.id == card.id;
            });
            if (same == entry.deck.cards.end()) {
                if (state.last_grade && state.last_grade->card_id == card.id) state.last_grade.reset();
                auto& retired = state.cards.at(card.id);
                // Keep today's quota on an inactive key when it was already spent.
                if (retired.introduced == today()) {
                    state.cards.emplace(card.id + '\n' + std::to_string(state.review_sequence), retired);
                }
                state.cards.erase(card.id);
                reset = true;
            }
        }
    }
    if (reset) save_state(entry.file, state);
    try {
        atomic_write(entry.file, text);
    } catch (...) {
        if (reset && read_file(entry.file, max_deck_bytes) == current) save_state(entry.file, entry.state);
        throw;
    }
    if (reset) entry.state = std::move(state);
    entry.csv = std::move(text);
    entry.deck = std::move(deck);
}

Settings Storage::load_settings() const {
    const auto data = read_file(config_ / "settings.json", 4096);
    if (!data) return {};
    try {
        const auto json = read_json(*data);
        const auto limit = saved_integer(json.at("new_cards_per_day"), 3, 20);
        if (limit != 3 && limit != 5 && limit != 10 && limit != 20) throw std::runtime_error("Invalid daily limit.");
        const auto wpm = json.contains("morse_wpm") ? saved_integer(json.at("morse_wpm"), 5, 18) : 15;
        Settings settings{static_cast<int>(limit), Reveal::both, static_cast<int>(wpm)};
        const auto key = json.at("reveal_key").get<std::string>();
        if (key == "space") settings.reveal = Reveal::space;
        else if (key == "enter") settings.reveal = Reveal::enter;
        else if (key != "both") throw std::runtime_error("Invalid reveal key.");
        return settings;
    } catch (const std::exception&) {
        throw std::runtime_error("Settings file is unreadable. Check ~/.config/flashcardzero/settings.json.");
    }
}

void Storage::save_settings(const Settings& settings) const {
    const Json json = {{"version", 1}, {"new_cards_per_day", settings.daily_limit},
                       {"reveal_key", reveal_name(settings.reveal)}, {"morse_wpm", settings.morse_wpm}};
    atomic_write(config_ / "settings.json", json.dump(2) + '\n');
}

} // namespace flashcard

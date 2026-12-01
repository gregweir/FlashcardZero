#pragma once

#include "app.hpp"

namespace flashcard {

class Keyboard {
public:
    Keyboard();
    ~Keyboard();
    void dispatch(App& app);
    bool available() const;
private:
    class Input;
    std::unique_ptr<Input> input_;
};

} // namespace flashcard

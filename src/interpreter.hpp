#pragma once

#include <ostream>
#include <stdexcept>
#include <string>

namespace splinter {

class InterpreterError : public std::runtime_error {
public:
    // An interpreter error reports a diagnostic suitable for the command-line caller.
    InterpreterError(const std::string& message);
};

// Executes Python-subset source and writes programme output to the supplied stream.
void execute(const std::string& source, std::ostream& output);

} // namespace splinter

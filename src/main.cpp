#include "lexer.hpp"
#include "interpreter.hpp"

#include <fstream>
#include <iostream>
#include <iterator>
#include <sstream>
#include <string>

int main(int argc, char* argv[]) {
    std::string source;

    // The command accepts one optional source file or reads source from standard input.
    if (argc > 2) {
        std::cerr << "Usage: splinter [source-file]\n";
        return 1;
    }
    if (argc == 2) {
        std::ifstream input(argv[1]);
        if (!input) {
            std::cerr << "Could not open '" << argv[1] << "'\n";
            return 1;
        }
        source.assign(std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>());
    } else {
        source.assign(std::istreambuf_iterator<char>(std::cin), std::istreambuf_iterator<char>());
    }
    try {
        splinter::execute(source, std::cout);
    } catch (const splinter::InterpreterError& error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
    return 0;
}

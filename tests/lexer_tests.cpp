#include "lexer.hpp"

#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace splinter;

namespace {
void require(bool condition, const std::string& message) {
    if (!condition) throw std::runtime_error(message);
}

void testValidTokensAndLocations() {
    // This case verifies token kinds, token boundaries, and both newline and EOF locations.
    const auto tokens = Lexer("name = 12 + 'hi'\n_and // 2").scanTokens();
    const std::vector<TokenKind> expected{
        TokenKind::Identifier, TokenKind::Assign, TokenKind::Integer, TokenKind::Plus,
        TokenKind::String, TokenKind::Newline, TokenKind::Identifier, TokenKind::FloorSlash,
        TokenKind::Integer, TokenKind::EndOfFile,
    };
    require(tokens.size() == expected.size(), "unexpected token count");
    for (std::size_t i = 0; i < expected.size(); ++i)
        require(tokens[i].kind == expected[i], "unexpected token kind at index " + std::to_string(i));
    require(tokens[0].location.line == 1 && tokens[0].location.column == 1, "first token location is incorrect");
    require(tokens[2].location.column == 8, "integer token column is incorrect");
    require(tokens[5].location.line == 1 && tokens[5].location.column == 17, "newline location is incorrect");
    require(tokens[6].location.line == 2 && tokens[6].location.column == 1, "second-line token location is incorrect");
    require(tokens.back().location.line == 2 && tokens.back().location.column == 10, "EOF location is incorrect");
}

void testOperatorsAndKeywords() {
    const auto tokens = Lexer("== != <= >= ** and or not").scanTokens();
    const std::vector<TokenKind> expected{TokenKind::Equal, TokenKind::NotEqual, TokenKind::LessEqual,
        TokenKind::GreaterEqual, TokenKind::Power, TokenKind::And, TokenKind::Or, TokenKind::Not,
        TokenKind::EndOfFile};
    require(tokens.size() == expected.size(), "unexpected operator token count");
    for (std::size_t i = 0; i < expected.size(); ++i)
        require(tokens[i].kind == expected[i], "unexpected operator token kind");
}

void testMalformedInput() {
    // Malformed input should be rejected with the position at which it became invalid.
    try {
        (void)Lexer("@ ").scanTokens();
        throw std::runtime_error("invalid character was accepted");
    } catch (const LexerError& error) {
        require(error.location().line == 1 && error.location().column == 1, "invalid-character location is incorrect");
    }
    try {
        (void)Lexer("\n 'open").scanTokens();
        throw std::runtime_error("unterminated string was accepted");
    } catch (const LexerError& error) {
        require(error.location().line == 2 && error.location().column == 2, "string-error location is incorrect");
    }
}

void testDecimalsCommentsAndOperators() {
    const auto tokens = Lexer("pi = 3.1415 # comment\nx//=2").scanTokens();
    const std::vector<TokenKind> expected{
        TokenKind::Identifier, TokenKind::Assign, TokenKind::Integer,
        TokenKind::Newline, TokenKind::Identifier, TokenKind::FloorSlash,
        TokenKind::Assign, TokenKind::Integer, TokenKind::EndOfFile,
    };
    require(tokens.size() == expected.size(), "unexpected boundary token count");
    for (std::size_t i = 0; i < expected.size(); ++i)
        require(tokens[i].kind == expected[i], "unexpected boundary token kind");
    require(tokens[2].lexeme == "3.1415", "decimal lexeme is incorrect");
}

void testLexerDiagnostics() {
    try {
        (void)Lexer("value = ! 1").scanTokens();
        throw std::runtime_error("invalid bang operator was accepted");
    } catch (const LexerError& error) {
        require(error.location().column == 9, "bang diagnostic column is incorrect");
        require(std::string(error.what()).find("unexpected character '!'", 0) != std::string::npos,
            "bang diagnostic message is incorrect");
    }

    try {
        (void)Lexer("first\nsecond\ntext = 'unfinished").scanTokens();
        throw std::runtime_error("unterminated string was accepted");
    } catch (const LexerError& error) {
        require(error.location().line == 3 && error.location().column == 8,
            "unterminated string location is incorrect");
    }
}

void testEscapedStrings() {
    const auto tokens = Lexer("'it\\'s fine' \"a\\\\b\"").scanTokens();
    const std::vector<TokenKind> expected{
        TokenKind::String, TokenKind::String, TokenKind::EndOfFile,
    };
    require(tokens.size() == expected.size(), "unexpected escaped-string token count");
    for (std::size_t i = 0; i + 1 < tokens.size(); ++i)
        require(tokens[i].kind == expected[i], "unexpected escaped-string token kind");
    require(tokens[0].lexeme == "'it\\'s fine'", "single-quoted escaped string lexeme is incorrect");
    require(tokens[1].lexeme == "\"a\\\\b\"", "backslash string lexeme is incorrect");

    try {
        (void)Lexer("'unterminated\\").scanTokens();
        throw std::runtime_error("trailing escape was accepted");
    } catch (const LexerError& error) {
        require(error.location().line == 1 && error.location().column == 1,
            "trailing-escape diagnostic location is incorrect");
    }
}
} // namespace

int main() {
    try {
        testValidTokensAndLocations();
        testOperatorsAndKeywords();
        testMalformedInput();
        testDecimalsCommentsAndOperators();
        testLexerDiagnostics();
        testEscapedStrings();
        std::cout << "All lexer tests passed.\n";
    } catch (const std::exception& error) {
        std::cerr << "Lexer test failed: " << error.what() << '\n';
        return 1;
    }
    return 0;
}

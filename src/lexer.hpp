#pragma once

#include "token.hpp"

#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace splinter {

class LexerError : public std::runtime_error {
public:
    LexerError(SourceLocation location, const std::string& message);
    /// The source position associated with this diagnostic.
    [[nodiscard]] SourceLocation location() const noexcept { return location_; }

private:
    SourceLocation location_;
};

class Lexer {
public:
    /// The lexer keeps a copy of the source text, independent of the caller's string lifetime.
    explicit Lexer(std::string_view source);

    /// Scans the complete input and appends an EOF token; each lexer instance is used once.
    [[nodiscard]] std::vector<Token> scanTokens();

private:
    [[nodiscard]] bool isAtEnd() const noexcept;
    char advance();
    [[nodiscard]] bool match(char expected);
    [[nodiscard]] char peek() const noexcept;
    [[nodiscard]] char peekNext() const noexcept;
    void addToken(TokenKind kind);
    void scanToken();
    void scanIdentifier();
    void scanNumber();
    void scanString(char quote);
    [[noreturn]] void error(SourceLocation location, const std::string& message) const;

    std::string source_;
    std::vector<Token> tokens_;
    // `start_` marks the current lexeme, whilst `current_` points to the next unread byte.
    std::size_t start_{0};
    std::size_t current_{0};
    std::size_t line_{1};
    std::size_t column_{1};
    std::size_t startLine_{1};
    std::size_t startColumn_{1};
};

} // namespace splinter

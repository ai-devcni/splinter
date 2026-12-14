#pragma once

#include <cstddef>
#include <string>

namespace splinter {

/// A one-based source position used by tokens and diagnostics.
struct SourceLocation {
    std::size_t line{1};
    std::size_t column{1};
};

/// Token categories recognised by the initial lexer.
enum class TokenKind {
    EndOfFile,
    Newline,
    Identifier,
    Integer,
    String,

    LeftParen, RightParen,
    LeftBracket, RightBracket,
    LeftBrace, RightBrace,
    Comma, Colon, Dot,

    Plus, Minus, Star, Slash, FloorSlash, Percent, Power,
    Assign, Equal, NotEqual, Less, LessEqual, Greater, GreaterEqual,

    And, Or, Not,
};

struct Token {
    TokenKind kind;            ///< Syntactic category of this token.
    std::string lexeme;         ///< Exact source spelling, including string quotes.
    SourceLocation location;   ///< Position of the token's first character.
};

} // namespace splinter

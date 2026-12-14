#include "lexer.hpp"

#include <cctype>
#include <sstream>
#include <unordered_map>

namespace splinter {

namespace {
std::string formatError(SourceLocation location, const std::string& message) {
    std::ostringstream out;
    out << "line " << location.line << ", column " << location.column << ": " << message;
    return out.str();
}
} // namespace

LexerError::LexerError(SourceLocation location, const std::string& message)
    : std::runtime_error(formatError(location, message)), location_(location) {}

Lexer::Lexer(std::string_view source) : source_(source) {}

std::vector<Token> Lexer::scanTokens() {
    while (!isAtEnd()) {
        start_ = current_;
        startLine_ = line_;
        startColumn_ = column_;
        scanToken();
    }
    // EOF follows the final source character, including any trailing whitespace.
    tokens_.push_back({TokenKind::EndOfFile, "", {line_, column_}});
    return tokens_;
}

bool Lexer::isAtEnd() const noexcept { return current_ >= source_.size(); }

char Lexer::advance() {
    const char c = source_[current_++];
    ++column_;
    return c;
}

bool Lexer::match(char expected) {
    if (isAtEnd() || source_[current_] != expected) return false;
    advance();
    return true;
}

char Lexer::peek() const noexcept { return isAtEnd() ? '\0' : source_[current_]; }

char Lexer::peekNext() const noexcept {
    return current_ + 1 >= source_.size() ? '\0' : source_[current_ + 1];
}

void Lexer::addToken(TokenKind kind) {
    tokens_.push_back({kind, source_.substr(start_, current_ - start_), {startLine_, startColumn_}});
}

void Lexer::scanToken() {
    const char c = advance();
    switch (c) {
    case ' ': case '\r': case '\t': break;
    case '#': while (!isAtEnd() && peek() != '\n') advance(); break;
    case '\n':
        tokens_.push_back({TokenKind::Newline, "\n", {startLine_, startColumn_}});
        // The newline belongs to the line it ends; the next line starts at column one.
        ++line_;
        column_ = 1;
        break;
    case '(': addToken(TokenKind::LeftParen); break;
    case ')': addToken(TokenKind::RightParen); break;
    case '[': addToken(TokenKind::LeftBracket); break;
    case ']': addToken(TokenKind::RightBracket); break;
    case '{': addToken(TokenKind::LeftBrace); break;
    case '}': addToken(TokenKind::RightBrace); break;
    case ',': addToken(TokenKind::Comma); break;
    case ':': addToken(TokenKind::Colon); break;
    case '.': addToken(TokenKind::Dot); break;
    case '+': addToken(TokenKind::Plus); break;
    case '-': addToken(TokenKind::Minus); break;
    case '%': addToken(TokenKind::Percent); break;
    case '*': addToken(match('*') ? TokenKind::Power : TokenKind::Star); break;
    case '/': addToken(match('/') ? TokenKind::FloorSlash : TokenKind::Slash); break;
    case '=': addToken(match('=') ? TokenKind::Equal : TokenKind::Assign); break;
    case '!':
        if (match('=')) addToken(TokenKind::NotEqual);
        else error({startLine_, startColumn_}, "unexpected character '!'");
        break;
    case '<': addToken(match('=') ? TokenKind::LessEqual : TokenKind::Less); break;
    case '>': addToken(match('=') ? TokenKind::GreaterEqual : TokenKind::Greater); break;
    case '\'': case '"': scanString(c); break;
    default:
        if (std::isdigit(static_cast<unsigned char>(c))) scanNumber();
        else if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') scanIdentifier();
        else error({startLine_, startColumn_}, std::string("unexpected character '") + c + "'");
    }
}

void Lexer::scanIdentifier() {
    while (std::isalnum(static_cast<unsigned char>(peek())) || peek() == '_') advance();
    const auto text = source_.substr(start_, current_ - start_);
    // These words are reserved; every other spelling remains an identifier.
    static const std::unordered_map<std::string, TokenKind> keywords{
        {"and", TokenKind::And}, {"or", TokenKind::Or}, {"not", TokenKind::Not},
    };
    const auto found = keywords.find(text);
    addToken(found == keywords.end() ? TokenKind::Identifier : found->second);
}

void Lexer::scanNumber() {
    // Integer and decimal spellings are recognised; numeric conversion belongs to evaluation.
    while (std::isdigit(static_cast<unsigned char>(peek()))) advance();
    if (peek() == '.' && std::isdigit(static_cast<unsigned char>(peekNext()))) {
        advance();
        while (std::isdigit(static_cast<unsigned char>(peek()))) advance();
    }
    addToken(TokenKind::Integer);
}

void Lexer::scanString(char quote) {
    // An escape keeps the following character inside the string; this stage preserves the raw spelling.
    while (!isAtEnd() && peek() != quote) {
        if (peek() == '\n') error({startLine_, startColumn_}, "unterminated string literal");
        if (peek() == '\\') {
            advance();
            if (isAtEnd()) error({startLine_, startColumn_}, "unterminated string literal");
        }
        advance();
    }
    if (isAtEnd()) error({startLine_, startColumn_}, "unterminated string literal");
    advance();
    addToken(TokenKind::String);
}

[[noreturn]] void Lexer::error(SourceLocation location, const std::string& message) const {
    throw LexerError(location, message);
}

} // namespace splinter

#include "interpreter.hpp"
#include "lexer.hpp"

#include <cmath>
#include <algorithm>
#include <cctype>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <unordered_map>
#include <utility>
#include <variant>
#include <vector>

namespace splinter {

namespace {

struct Environment;
struct Expr;
struct Stmt;
using ExprPtr = std::shared_ptr<Expr>;
using StmtPtr = std::shared_ptr<Stmt>;

struct Callable {
    // A callable retains the information needed to run in its lexical environment.
    std::vector<std::string> parameters;
    std::vector<StmtPtr> body;
    std::shared_ptr<Environment> environment;
};

struct Value {
    // Each value carries a kind and the data associated with that kind.
    enum class Kind { None, Number, String, List, Callable };
    Kind kind{Kind::None};
    double number{0};
    std::string text;
    std::vector<Value> list;
    std::shared_ptr<Callable> callable;

    static Value none() { return {}; }
    static Value makeNumber(double value) { Value result; result.kind = Kind::Number; result.number = value; return result; }
    static Value boolean(bool value) { return makeNumber(value ? 1 : 0); }
    static Value string(std::string value) { Value result; result.kind = Kind::String; result.text = std::move(value); return result; }
    static Value makeList(std::vector<Value> value) { Value result; result.kind = Kind::List; result.list = std::move(value); return result; }
};

struct Environment : std::enable_shared_from_this<Environment> {
    // A local environment falls back to its parent for names that were not declared locally.
    explicit Environment(std::shared_ptr<Environment> parent = {}) : parent(std::move(parent)) {}
    std::map<std::string, Value> values;
    std::shared_ptr<Environment> parent;

    void define(const std::string& name, Value value) { values[name] = std::move(value); }
    Value get(const std::string& name) const {
        if (values.contains(name)) return values.at(name);
        if (parent) return parent->get(name);
        throw std::runtime_error("name '" + name + "' is not defined");
    }
    void assign(const std::string& name, Value value) {
        if (values.contains(name)) { values[name] = std::move(value); return; }
        if (parent) { parent->assign(name, std::move(value)); return; }
        throw std::runtime_error("name '" + name + "' is not defined");
    }
};
//
struct Expr {
    enum class Kind { Literal, Identifier, Unary, Binary, Call, List, Subscript };
    Kind kind;
    Value value;
    std::string text;
    TokenKind op{TokenKind::EndOfFile};
    ExprPtr left;
    ExprPtr right;
    std::vector<ExprPtr> arguments;

    static ExprPtr makeLiteral(Value value) { return std::make_shared<Expr>(Kind::Literal, std::move(value), "", TokenKind::EndOfFile, nullptr, nullptr); }
    static ExprPtr makeIdentifier(std::string name) { return std::make_shared<Expr>(Kind::Identifier, Value::none(), std::move(name), TokenKind::EndOfFile, nullptr, nullptr); }
    Expr(Kind kind, Value value, std::string text, TokenKind op, ExprPtr left, ExprPtr right)
        : kind(kind), value(std::move(value)), text(std::move(text)), op(op), left(std::move(left)), right(std::move(right)) {}
};

struct Stmt {
    enum class Kind { Expression, Assignment, Print, If, While, For, Def, Return, Break, Continue };
    Kind kind;
    std::string text;
    ExprPtr expression;
    ExprPtr value;
    ExprPtr target;
    std::vector<std::pair<ExprPtr, std::vector<StmtPtr>>> branches;
    std::vector<StmtPtr> elseBlock;
    std::vector<std::string> parameters;
    std::vector<StmtPtr> body;
};

struct ReturnSignal { Value value; };
struct BreakSignal {};
struct ContinueSignal {};

std::string trim(const std::string& text) {
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos) return {};
    const auto last = text.find_last_not_of(" \t\r");
    return text.substr(first, last - first + 1);
}

std::size_t indentation(const std::string& line) {
    // Tabs count as four columns so block indentation remains consistent with common Python formatting.
    std::size_t result = 0;
    for (char c : line) {
        if (c == ' ') ++result;
        else if (c == '\t') result += 4;
        else break;
    }
    return result;
}

std::string stripComment(const std::string& line) {
    // A hash starts a comment only outside a string literal.
    bool quote = false;
    char quoteChar = '\0';
    bool escaped = false;
    std::string result;
    for (char c : line) {
        if (escaped) { result += c; escaped = false; continue; }
        if (c == '\\' && quote) { result += c; escaped = true; continue; }
        if (quote) {
            result += c;
            if (c == quoteChar) quote = false;
        } else if (c == '\'' || c == '"') {
            quote = true;
            quoteChar = c;
            result += c;
        } else if (c == '#') {
            break;
        } else {
            result += c;
        }
    }
    return result;
}

std::string unquote(const std::string& lexeme) {
    // This subset decodes the escape sequences it currently supports.
    if (lexeme.size() < 2) return lexeme;
    char quote = lexeme.front();
    if (lexeme.back() != quote) return lexeme;
    std::string result;
    for (std::size_t i = 1; i + 1 < lexeme.size(); ++i) {
        if (lexeme[i] == '\\' && i + 1 < lexeme.size() - 1) {
            char next = lexeme[++i];
            switch (next) {
            case 'n': result += '\n'; break;
            case 't': result += '\t'; break;
            case 'r': result += '\r'; break;
            default: result += next; break;
            }
        } else {
            result += lexeme[i];
        }
    }
    return result;
}

struct RawLine { std::size_t indent; std::string text; };
//
std::vector<RawLine> linesOf(const std::string& source) {
    // Source is normalised into non-empty lines before the indentation-aware parser examines it.
    std::vector<RawLine> result;
    std::istringstream input(source);
    std::string line;
    while (std::getline(input, line)) {
        line = stripComment(line);
        if (trim(line).empty()) continue;
        result.push_back({indentation(line), trim(line)});
    }
    return result;
}

std::vector<Token> expressionTokens(const std::string& source) {
    // Expressions do not contain newlines, so newline tokens are removed before expression parsing.
    std::vector<Token> tokens;
    try {
        tokens = Lexer(source).scanTokens();
    } catch (const LexerError& error) {
        throw std::runtime_error(error.what());
    }
    tokens.erase(std::remove_if(tokens.begin(), tokens.end(),
        [](const Token& token) { return token.kind == TokenKind::Newline; }),
        tokens.end());
    if (!tokens.empty() && tokens.back().kind == TokenKind::EndOfFile) tokens.pop_back();
    return tokens;
}

class ExpressionParser {
public:
    // The parser follows the expression precedence used by the supported subset.
    explicit ExpressionParser(std::vector<Token> tokens) : tokens_(std::move(tokens)) {}

    ExprPtr parse() {
        auto result = parseOr();
        if (!isAtEnd()) throw std::runtime_error("unexpected token '" + peek().lexeme + "'");
        return result;
    }

private:
    std::vector<Token> tokens_;
    std::size_t position_{0};

    bool isAtEnd() const { return position_ >= tokens_.size(); }
    const Token& peek() const { return tokens_[position_]; }
    const Token& previous() const { return tokens_[position_ - 1]; }
    const Token& advance() { return tokens_[position_++]; }
    bool match(TokenKind kind) {
        if (isAtEnd() || peek().kind != kind) return false;
        advance();
        return true;
    }

    ExprPtr parseOr() {
        auto expr = parseAnd();
        while (match(TokenKind::Or)) {
            auto right = parseAnd();
            expr = std::make_shared<Expr>(Expr::Kind::Binary, Value::none(), "", TokenKind::Or, expr, right);
        }
        return expr;
    }

    ExprPtr parseAnd() {
        auto expr = parseComparison();
        while (match(TokenKind::And)) {
            auto right = parseComparison();
            expr = std::make_shared<Expr>(Expr::Kind::Binary, Value::none(), "", TokenKind::And, expr, right);
        }
        return expr;
    }

    ExprPtr parseComparison() {
        auto expr = parseTerm();
        while (!isAtEnd()) {
            TokenKind op = peek().kind;
            if (op != TokenKind::Equal && op != TokenKind::NotEqual &&
                op != TokenKind::Less && op != TokenKind::LessEqual &&
                op != TokenKind::Greater && op != TokenKind::GreaterEqual) break;
            advance();
            expr = std::make_shared<Expr>(Expr::Kind::Binary, Value::none(), "", op, expr, parseTerm());
        }
        return expr;
    }

    ExprPtr parseTerm() {
        auto expr = parseFactor();
        while (!isAtEnd() && (peek().kind == TokenKind::Plus || peek().kind == TokenKind::Minus)) {
            TokenKind op = advance().kind;
            expr = std::make_shared<Expr>(Expr::Kind::Binary, Value::none(), "", op, expr, parseFactor());
        }
        return expr;
    }

    ExprPtr parseFactor() {
        auto expr = parseUnary();
        while (!isAtEnd()) {
            TokenKind op = peek().kind;
            if (op != TokenKind::Star && op != TokenKind::Slash &&
                op != TokenKind::FloorSlash && op != TokenKind::Percent) break;
            advance();
            expr = std::make_shared<Expr>(Expr::Kind::Binary, Value::none(), "", op, expr, parseUnary());
        }
        return expr;
    }

    ExprPtr parseUnary() {
        if (match(TokenKind::Not)) return std::make_shared<Expr>(Expr::Kind::Unary, Value::none(), "", TokenKind::Not, parseUnary(), nullptr);
        if (match(TokenKind::Minus)) return std::make_shared<Expr>(Expr::Kind::Unary, Value::none(), "", TokenKind::Minus, parseUnary(), nullptr);
        if (match(TokenKind::Plus)) return std::make_shared<Expr>(Expr::Kind::Unary, Value::none(), "", TokenKind::Plus, parseUnary(), nullptr);
        return parsePower();
    }

    ExprPtr parsePower() {
        auto expr = parsePostfix();
        if (match(TokenKind::Power)) {
            expr = std::make_shared<Expr>(Expr::Kind::Binary, Value::none(), "", TokenKind::Power, expr, parseUnary());
        }
        return expr;
    }

    ExprPtr parsePostfix() {
        auto expr = parsePrimary();
        while (true) {
            if (match(TokenKind::LeftParen)) {
                std::vector<ExprPtr> arguments;
                if (!match(TokenKind::RightParen)) {
                    do {
                        arguments.push_back(parseOr());
                    } while (match(TokenKind::Comma));
                    if (!match(TokenKind::RightParen)) throw std::runtime_error("expected ')' after call arguments");
                }
                auto call = std::make_shared<Expr>(Expr::Kind::Call, Value::none(), "", TokenKind::EndOfFile, expr, nullptr);
                call->arguments = std::move(arguments);
                expr = call;
            } else if (match(TokenKind::LeftBracket)) {
                auto index = parseOr();
                if (!match(TokenKind::RightBracket)) throw std::runtime_error("expected ']' after subscript");
                expr = std::make_shared<Expr>(Expr::Kind::Subscript, Value::none(), "", TokenKind::EndOfFile, expr, index);
            } else {
                break;
            }
        }
        return expr;
    }

    ExprPtr parsePrimary() {
        if (match(TokenKind::Integer)) {
            const Token& token = previous();
            return Expr::makeLiteral(Value::makeNumber(std::stod(token.lexeme)));
        }
        if (match(TokenKind::String)) {
            const Token& token = previous();
            return Expr::makeLiteral(Value::string(unquote(token.lexeme)));
        }
        if (match(TokenKind::Identifier)) {
            const Token& token = previous();
            if (token.lexeme == "True") return Expr::makeLiteral(Value::boolean(true));
            if (token.lexeme == "False") return Expr::makeLiteral(Value::boolean(false));
            if (token.lexeme == "None") return Expr::makeLiteral(Value::none());
            return Expr::makeIdentifier(token.lexeme);
        }
        if (match(TokenKind::LeftParen)) {
            auto expr = parseOr();
            if (!match(TokenKind::RightParen)) throw std::runtime_error("expected ')'");
            return expr;
        }
        if (match(TokenKind::LeftBracket)) {
            auto listExpr = std::make_shared<Expr>(Expr::Kind::List, Value::none(), "", TokenKind::EndOfFile, nullptr, nullptr);
            if (!match(TokenKind::RightBracket)) {
                do { listExpr->arguments.push_back(parseOr()); } while (match(TokenKind::Comma));
                if (!match(TokenKind::RightBracket)) throw std::runtime_error("expected ']'");
            }
            return listExpr;
        }
        throw std::runtime_error(isAtEnd() ? "expected expression" : "unexpected token '" + peek().lexeme + "'");
    }
};

ExprPtr parseExpression(const std::string& text) {
    return ExpressionParser(expressionTokens(text)).parse();
}

bool isTruthy(const Value& value) {
    switch (value.kind) {
    case Value::Kind::None: return false;
    case Value::Kind::Number: return value.number != 0;
    case Value::Kind::String: return !value.text.empty();
    case Value::Kind::List: return !value.list.empty();
    case Value::Kind::Callable: return true;
    }
    return false;
}

std::string valueText(const Value& value) {
    switch (value.kind) {
    case Value::Kind::None: return "None";
    case Value::Kind::Number:
        if (std::floor(value.number) == value.number) return std::to_string(static_cast<long long>(value.number));
        return std::to_string(value.number);
    case Value::Kind::String: return value.text;
    case Value::Kind::List: {
        std::ostringstream out;
        out << '[';
        for (std::size_t i = 0; i < value.list.size(); ++i) {
            if (i) out << ", ";
            out << valueText(value.list[i]);
        }
        out << ']';
        return out.str();
    }
    case Value::Kind::Callable: return "<function>";
    }
    return "";
}

Value evaluate(const ExprPtr& expression, const std::shared_ptr<Environment>& environment, std::ostream& output);

bool equals(const Value& left, const Value& right) {
    // Equality compares nested lists recursively and keeps mismatched value kinds distinct.
    if (left.kind != right.kind) return false;
    switch (left.kind) {
    case Value::Kind::None: return true;
    case Value::Kind::Number: return left.number == right.number;
    case Value::Kind::String: return left.text == right.text;
    case Value::Kind::List:
        if (left.list.size() != right.list.size()) return false;
        for (std::size_t i = 0; i < left.list.size(); ++i) if (!equals(left.list[i], right.list[i])) return false;
        return true;
    case Value::Kind::Callable: return left.callable == right.callable;
    }
    return false;
}

void executeBlock(const std::vector<StmtPtr>& block, const std::shared_ptr<Environment>& environment, std::ostream& output);

Value evaluate(const ExprPtr& expression, const std::shared_ptr<Environment>& environment, std::ostream& output) {
    switch (expression->kind) {
    case Expr::Kind::Literal: return expression->value;
    case Expr::Kind::Identifier: return environment->get(expression->text);
    case Expr::Kind::Unary: {
        Value operand = evaluate(expression->left, environment, output);
        if (expression->op == TokenKind::Not) return Value::boolean(!isTruthy(operand));
        if (expression->op == TokenKind::Minus) {
            if (operand.kind != Value::Kind::Number) throw std::runtime_error("unary '-' requires a number");
            return Value::makeNumber(-operand.number);
        }
        if (expression->op == TokenKind::Plus) {
            if (operand.kind != Value::Kind::Number) throw std::runtime_error("unary '+' requires a number");
        }
        return operand;
    }
    case Expr::Kind::Binary: {
        Value left = evaluate(expression->left, environment, output);
        // Short-circuiting avoids evaluating the right operand when the left result already determines it.
        if (expression->op == TokenKind::And) return isTruthy(left) ? evaluate(expression->right, environment, output) : left;
        if (expression->op == TokenKind::Or) return isTruthy(left) ? left : evaluate(expression->right, environment, output);
        Value right = evaluate(expression->right, environment, output);
        switch (expression->op) {
        case TokenKind::Plus:
            if (left.kind == Value::Kind::Number && right.kind == Value::Kind::Number) return Value::makeNumber(left.number + right.number);
            if (left.kind == Value::Kind::String && right.kind == Value::Kind::String) return Value::string(left.text + right.text);
            if (left.kind == Value::Kind::List && right.kind == Value::Kind::List) { auto result = left.list; result.insert(result.end(), right.list.begin(), right.list.end()); return Value::makeList(result); }
            throw std::runtime_error("operator '+' does not support these values");
        case TokenKind::Minus:
            if (left.kind == Value::Kind::Number && right.kind == Value::Kind::Number) return Value::makeNumber(left.number - right.number);
            break;
        case TokenKind::Star:
            if (left.kind == Value::Kind::Number && right.kind == Value::Kind::Number) return Value::makeNumber(left.number * right.number);
            break;
        case TokenKind::Slash:
            if (left.kind == Value::Kind::Number && right.kind == Value::Kind::Number) {
                if (right.number == 0) throw std::runtime_error("division by zero");
                return Value::makeNumber(left.number / right.number);
            }
            break;
        case TokenKind::FloorSlash:
            if (left.kind == Value::Kind::Number && right.kind == Value::Kind::Number) {
                if (right.number == 0) throw std::runtime_error("division by zero");
                return Value::makeNumber(std::floor(left.number / right.number));
            }
            break;
        case TokenKind::Percent:
            if (left.kind == Value::Kind::Number && right.kind == Value::Kind::Number) {
                if (right.number == 0) throw std::runtime_error("division by zero");
                return Value::makeNumber(std::fmod(left.number, right.number));
            }
            break;
        case TokenKind::Power:
            if (left.kind == Value::Kind::Number && right.kind == Value::Kind::Number) return Value::makeNumber(std::pow(left.number, right.number));
            break;
        case TokenKind::Equal: return Value::boolean(equals(left, right));
        case TokenKind::NotEqual: return Value::boolean(!equals(left, right));
        case TokenKind::Less:
            if (left.kind == Value::Kind::Number && right.kind == Value::Kind::Number) return Value::boolean(left.number < right.number);
            break;
        case TokenKind::LessEqual:
            if (left.kind == Value::Kind::Number && right.kind == Value::Kind::Number) return Value::boolean(left.number <= right.number);
            break;
        case TokenKind::Greater:
            if (left.kind == Value::Kind::Number && right.kind == Value::Kind::Number) return Value::boolean(left.number > right.number);
            break;
        case TokenKind::GreaterEqual:
            if (left.kind == Value::Kind::Number && right.kind == Value::Kind::Number) return Value::boolean(left.number >= right.number);
            break;
        default: break;
        }
        throw std::runtime_error("unsupported operation");
    }
    case Expr::Kind::Call: {
        std::string name;
        if (expression->left->kind == Expr::Kind::Identifier) name = expression->left->text;
        else throw std::runtime_error("only named function calls are supported");
        std::vector<Value> arguments;
        for (const auto& argument : expression->arguments) arguments.push_back(evaluate(argument, environment, output));
        if (name == "print") {
            for (std::size_t i = 0; i < arguments.size(); ++i) {
                if (i) output << ' ';
                output << valueText(arguments[i]);
            }
            output << '\n';
            return Value::none();
        }
        if (name == "len") {
            if (arguments.size() != 1) throw std::runtime_error("len() expects one argument");
            if (arguments[0].kind == Value::Kind::List) return Value::makeNumber(arguments[0].list.size());
            if (arguments[0].kind == Value::Kind::String) return Value::makeNumber(arguments[0].text.size());
            throw std::runtime_error("len() expects a string or list");
        }
        if (name == "range") {
            // range() is materialised as a list because this interpreter represents every sequence with the same value type.
            long long start = 0;
            long long stop = 0;
            long long step = 1;
            if (arguments.empty() || arguments.size() > 3) throw std::runtime_error("range() expects 1 to 3 arguments");
            for (const Value& argument : arguments) {
                if (argument.kind != Value::Kind::Number) throw std::runtime_error("range() expects integer arguments");
                if (std::floor(argument.number) != argument.number) throw std::runtime_error("range() expects integer arguments");
            }
            if (arguments.size() == 1) stop = static_cast<long long>(arguments[0].number);
            if (arguments.size() >= 2) { start = static_cast<long long>(arguments[0].number); stop = static_cast<long long>(arguments[1].number); }
            if (arguments.size() == 3) step = static_cast<long long>(arguments[2].number);
            if (step == 0) throw std::runtime_error("range() step cannot be zero");
            std::vector<Value> values;
            if (step > 0) for (long long i = start; i < stop; i += step) values.push_back(Value::makeNumber(i));
            else for (long long i = start; i > stop; i += step) values.push_back(Value::makeNumber(i));
            return Value::makeList(std::move(values));
        }
        Value callable = environment->get(name);
        if (callable.kind != Value::Kind::Callable) throw std::runtime_error("'" + name + "' is not callable");
        const auto& function = *callable.callable;
        if (arguments.size() != function.parameters.size()) throw std::runtime_error("expected " + std::to_string(function.parameters.size()) + " arguments");
        auto local = std::make_shared<Environment>(function.environment);
        for (std::size_t i = 0; i < arguments.size(); ++i) local->define(function.parameters[i], arguments[i]);
        try {
            executeBlock(function.body, local, output);
        } catch (const ReturnSignal& result) {
            return result.value;
        }
        return Value::none();
    }
    case Expr::Kind::List: {
        std::vector<Value> values;
        for (const auto& element : expression->arguments) values.push_back(evaluate(element, environment, output));
        return Value::makeList(std::move(values));
    }
    case Expr::Kind::Subscript: {
        Value object = evaluate(expression->left, environment, output);
        Value index = evaluate(expression->right, environment, output);
        // Negative indices count backwards from the end of a list, as they do in Python.
        if (object.kind != Value::Kind::List || index.kind != Value::Kind::Number) throw std::runtime_error("only numeric list indexing is supported");
        long long position = static_cast<long long>(index.number);
        if (position < 0) position += static_cast<long long>(object.list.size());
        if (position < 0 || position >= static_cast<long long>(object.list.size())) throw std::runtime_error("list index out of range");
        return object.list[position];
    }
    }
    return Value::none();
}

std::vector<StmtPtr> parseBlock(const std::vector<RawLine>& lines, std::size_t& index, std::size_t indent);

ExprPtr parseForIterable(const std::string& text) {
    return parseExpression(text);
}

std::vector<StmtPtr> parseBlock(const std::vector<RawLine>& lines, std::size_t& index, std::size_t indent) {
    std::vector<StmtPtr> block;
    while (index < lines.size()) {
        // Lines outside the current indentation end the block; deeper indentation is rejected here.
        if (lines[index].indent < indent) break;
        if (lines[index].indent > indent) throw std::runtime_error("unexpected indentation");
        const std::string line = lines[index].text;
        ++index;

        if (line == "pass") continue;
        if (line == "break") { auto stmt = std::make_shared<Stmt>(); stmt->kind = Stmt::Kind::Break; block.push_back(stmt); continue; }
        if (line == "continue") { auto stmt = std::make_shared<Stmt>(); stmt->kind = Stmt::Kind::Continue; block.push_back(stmt); continue; }
        if (line.rfind("return", 0) == 0 && (line.size() == 6 || std::isspace(static_cast<unsigned char>(line[6])))) {
            auto stmt = std::make_shared<Stmt>(); stmt->kind = Stmt::Kind::Return;
            std::string rest = trim(line.substr(6));
            if (!rest.empty()) stmt->value = parseExpression(rest);
            block.push_back(stmt);
            continue;
        }
        if (line.rfind("if ", 0) == 0 && line.back() == ':') {
            auto stmt = std::make_shared<Stmt>(); stmt->kind = Stmt::Kind::If;
            stmt->branches.push_back({parseExpression(trim(line.substr(3, line.size() - 4))), {}});
            std::size_t suiteIndent = index < lines.size() ? lines[index].indent : indent + 1;
            if (suiteIndent <= indent) throw std::runtime_error("expected an indented block after 'if'");
            stmt->branches.back().second = parseBlock(lines, index, suiteIndent);
            while (index < lines.size() && lines[index].indent == indent && (lines[index].text.rfind("elif ", 0) == 0 || lines[index].text == "else:")) {
                std::string header = lines[index].text;
                ++index;
                if (header.rfind("elif ", 0) == 0) {
                    if (header.back() != ':') throw std::runtime_error("invalid 'elif' statement");
                    stmt->branches.push_back({parseExpression(trim(header.substr(5, header.size() - 6))), {}});
                } else {
                    stmt->branches.push_back({nullptr, {}});
                }
                if (index >= lines.size() || lines[index].indent <= indent) throw std::runtime_error("expected an indented block");
                std::size_t elifIndent = lines[index].indent;
                stmt->branches.back().second = parseBlock(lines, index, elifIndent);
            }
            block.push_back(stmt);
            continue;
        }
        if (line.rfind("while ", 0) == 0 && line.back() == ':') {
            auto stmt = std::make_shared<Stmt>(); stmt->kind = Stmt::Kind::While;
            stmt->expression = parseExpression(trim(line.substr(6, line.size() - 7)));
            if (index >= lines.size() || lines[index].indent <= indent) throw std::runtime_error("expected an indented block after 'while'");
            std::size_t suiteIndent = lines[index].indent;
            stmt->body = parseBlock(lines, index, suiteIndent);
            block.push_back(stmt);
            continue;
        }
        if (line.rfind("for ", 0) == 0 && line.back() == ':') {
            auto stmt = std::make_shared<Stmt>(); stmt->kind = Stmt::Kind::For;
            std::string header = trim(line.substr(4, line.size() - 5));
            std::size_t inPosition = header.find(" in ");
            if (inPosition == std::string::npos) throw std::runtime_error("invalid 'for' statement");
            stmt->text = trim(header.substr(0, inPosition));
            stmt->expression = parseForIterable(trim(header.substr(inPosition + 4)));
            if (index >= lines.size() || lines[index].indent <= indent) throw std::runtime_error("expected an indented block after 'for'");
            std::size_t suiteIndent = lines[index].indent;
            stmt->body = parseBlock(lines, index, suiteIndent);
            block.push_back(stmt);
            continue;
        }
        if (line.rfind("def ", 0) == 0 && line.back() == ':') {
            auto stmt = std::make_shared<Stmt>(); stmt->kind = Stmt::Kind::Def;
            std::string header = trim(line.substr(4, line.size() - 5));
            std::size_t open = header.find('(');
            std::size_t close = header.find(')');
            if (open == std::string::npos || close == std::string::npos || close != header.size() - 1)
                throw std::runtime_error("invalid function definition");
            stmt->text = trim(header.substr(0, open));
            std::string parameters = trim(header.substr(open + 1, close - open - 1));
            if (!parameters.empty()) {
                std::istringstream input(parameters);
                std::string parameter;
                while (std::getline(input, parameter, ',')) stmt->parameters.push_back(trim(parameter));
            }
            if (index >= lines.size() || lines[index].indent <= indent) throw std::runtime_error("expected an indented block after function definition");
            std::size_t suiteIndent = lines[index].indent;
            stmt->body = parseBlock(lines, index, suiteIndent);
            block.push_back(stmt);
            continue;
        }

        std::size_t assignment = std::string::npos;
        // Assignment is handled separately so comparison operators such as == are not mistaken for assignments.
        for (std::size_t i = 0; i + 1 < line.size(); ++i) {
            const bool startsAssignment = i == 0 || (line[i - 1] != '=' &&
                line[i - 1] != '!' && line[i - 1] != '<' && line[i - 1] != '>');
            if (line[i] == '=' && line[i + 1] != '=' && startsAssignment) {
                assignment = i;
                break;
            }
        }
        if (assignment != std::string::npos) {
            auto stmt = std::make_shared<Stmt>(); stmt->kind = Stmt::Kind::Assignment;
            const std::string targetText = trim(line.substr(0, assignment));
            stmt->target = parseExpression(targetText);
            if (stmt->target->kind == Expr::Kind::Identifier) stmt->text = targetText;
            stmt->value = parseExpression(trim(line.substr(assignment + 1)));
            block.push_back(stmt);
        } else {
            auto stmt = std::make_shared<Stmt>(); stmt->kind = Stmt::Kind::Expression;
            stmt->expression = parseExpression(line);
            block.push_back(stmt);
        }
    }
    return block;
}

void executeBlock(const std::vector<StmtPtr>& block, const std::shared_ptr<Environment>& environment, std::ostream& output) {
    // Break, continue and return use lightweight signals to unwind the surrounding statements.
    for (const auto& statement : block) {
        switch (statement->kind) {
        case Stmt::Kind::Expression:
            (void)evaluate(statement->expression, environment, output);
            break;
        case Stmt::Kind::Assignment:
            if (statement->target && statement->target->kind == Expr::Kind::Subscript) {
                if (statement->target->left->kind != Expr::Kind::Identifier)
                    throw std::runtime_error("only named list subscript assignment is supported");
                Value object = evaluate(statement->target->left, environment, output);
                Value index = evaluate(statement->target->right, environment, output);
                if (object.kind != Value::Kind::List || index.kind != Value::Kind::Number)
                    throw std::runtime_error("only numeric list subscript assignment is supported");
                long long position = static_cast<long long>(index.number);
                if (position < 0) position += static_cast<long long>(object.list.size());
                if (position < 0 || position >= static_cast<long long>(object.list.size()))
                    throw std::runtime_error("list index out of range");
                object.list[position] = evaluate(statement->value, environment, output);
                environment->assign(statement->target->left->text, object);
            } else {
                environment->define(statement->text, evaluate(statement->value, environment, output));
            }
            break;
        case Stmt::Kind::Print:
            break;
        case Stmt::Kind::If:
            for (std::size_t i = 0; i < statement->branches.size(); ++i) {
                if (i == statement->branches.size() - 1 && statement->branches[i].first == nullptr) {
                    executeBlock(statement->branches[i].second, environment, output);
                    break;
                }
                if (isTruthy(evaluate(statement->branches[i].first, environment, output))) {
                    executeBlock(statement->branches[i].second, environment, output);
                    break;
                }
            }
            break;
        case Stmt::Kind::While:
            while (isTruthy(evaluate(statement->expression, environment, output))) {
                try { executeBlock(statement->body, environment, output); }
                catch (const BreakSignal&) { break; }
                catch (const ContinueSignal&) { continue; }
            }
            break;
        case Stmt::Kind::For: {
            Value iterable = evaluate(statement->expression, environment, output);
            if (iterable.kind == Value::Kind::List) {
                for (const auto& item : iterable.list) {
                    environment->define(statement->text, item);
                    try { executeBlock(statement->body, environment, output); }
                    catch (const BreakSignal&) { break; }
                    catch (const ContinueSignal&) { continue; }
                }
            } else {
                throw std::runtime_error("for loops currently require a list or range()");
            }
            break;
        }
        case Stmt::Kind::Def: {
            // A function captures the environment at definition time, which gives it lexical scope.
            auto callable = std::make_shared<Callable>();
            callable->parameters = statement->parameters;
            callable->body = statement->body;
            callable->environment = environment;
            Value value;
            value.kind = Value::Kind::Callable;
            value.callable = callable;
            environment->define(statement->text, value);
            break;
        }
        case Stmt::Kind::Return:
            throw ReturnSignal{statement->value ? evaluate(statement->value, environment, output) : Value::none()};
        case Stmt::Kind::Break:
            throw BreakSignal{};
        case Stmt::Kind::Continue:
            throw ContinueSignal{};
        }
    }
}

void executeInEnvironment(const std::string& source, const std::shared_ptr<Environment>& environment, std::ostream& output) {
    // Break, continue and return are valid only inside their respective programme constructs.
    auto lines = linesOf(source);
    std::size_t index = 0;
    if (!lines.empty() && lines[0].indent != 0) throw std::runtime_error("unexpected indentation");
    auto program = parseBlock(lines, index, 0);
    try {
        executeBlock(program, environment, output);
    } catch (const BreakSignal&) {
        throw std::runtime_error("'break' outside loop");
    } catch (const ContinueSignal&) {
        throw std::runtime_error("'continue' outside loop");
    } catch (const ReturnSignal&) {
        throw std::runtime_error("'return' outside function");
    }
}

} // namespace

InterpreterError::InterpreterError(const std::string& message) : std::runtime_error(message) {}

void execute(const std::string& source, std::ostream& output) {
    try {
        executeInEnvironment(source, std::make_shared<Environment>(), output);
    } catch (const std::exception& error) {
        throw InterpreterError(error.what());
    }
}

} // namespace splinter

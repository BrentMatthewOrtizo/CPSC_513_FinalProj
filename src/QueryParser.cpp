#include "QueryParser.h"

#include <charconv>
#include <cmath>
#include <cctype>
#include <limits>
#include <locale>
#include <sstream>

namespace pokedb {
namespace {

enum class Kind { Word, Number, String, Comparison, Semicolon, End };

struct Token {
    Kind kind;
    std::string_view text;
    std::size_t offset;
};

bool digit(char ch) { return ch >= '0' && ch <= '9'; }
bool word_start(char ch) { return (ch >= 'a' && ch <= 'z') || (ch >= 'A' && ch <= 'Z') || ch == '_'; }

char upper(char ch) {
    return ch >= 'a' && ch <= 'z' ? static_cast<char>(ch - 'a' + 'A') : ch;
}

bool keyword(const Token& token, std::string_view name) {
    if (token.kind != Kind::Word || token.text.size() != name.size()) {
        return false;
    }
    for (std::size_t i = 0; i < name.size(); ++i) {
        if (upper(token.text[i]) != name[i]) {
            return false;
        }
    }
    return true;
}

class Lexer {
public:
    explicit Lexer(std::string_view input) : input_(input) {}

    Token next() {
        while (position_ < input_.size() && std::isspace(static_cast<unsigned char>(input_[position_]))) {
            ++position_;
        }
        const auto start = position_;
        if (start == input_.size()) {
            return {Kind::End, {}, start};
        }
        const char ch = input_[position_++];
        if (word_start(ch)) {
            while (position_ < input_.size() && (word_start(input_[position_]) || digit(input_[position_]))) {
                ++position_;
            }
            return {Kind::Word, input_.substr(start, position_ - start), start};
        }
        if (digit(ch) || ch == '+' || ch == '-' || ch == '.') {
            return number(start);
        }
        if (ch == '\'' || ch == '"') {
            const auto end = input_.find(ch, position_);
            if (end == std::string_view::npos) {
                throw QueryParseError(start, "unterminated quoted string");
            }
            const auto text = input_.substr(position_, end - position_);
            position_ = end + 1;
            return {Kind::String, text, start};
        }
        if (ch == ';') {
            return {Kind::Semicolon, input_.substr(start, 1), start};
        }
        if (ch == '=' || ch == '<' || ch == '>' || ch == '!') {
            if (ch != '=' && position_ < input_.size() && input_[position_] == '=') {
                ++position_;
            } else if (ch == '!') {
                throw QueryParseError(start, "expected != comparison");
            }
            return {Kind::Comparison, input_.substr(start, position_ - start), start};
        }
        throw QueryParseError(start, "unexpected character");
    }

private:
    bool at(char ch) const {
        return position_ < input_.size() && input_[position_] == ch;
    }

    bool digits() {
        const auto start = position_;
        while (position_ < input_.size() && digit(input_[position_])) {
            ++position_;
        }
        return position_ != start;
    }

    Token number(std::size_t start) {
        position_ = start;
        if (at('+') || at('-')) {
            ++position_;
        }
        bool has_digits = digits();
        if (at('.')) {
            ++position_;
            has_digits = digits() || has_digits;
        }
        if (!has_digits) {
            throw QueryParseError(start, "invalid number");
        }
        if (at('e') || at('E')) {
            ++position_;
            if (at('+') || at('-')) {
                ++position_;
            }
            if (!digits()) {
                throw QueryParseError(start, "invalid numeric exponent");
            }
        }
        return {Kind::Number, input_.substr(start, position_ - start), start};
    }

    std::string_view input_;
    std::size_t position_ = 0;
};

template<class Integer>
Integer integer(Token token, std::string_view expectation) {
    const auto text = token.text.starts_with('+') ? token.text.substr(1) : token.text;
    Integer value{};
    const auto end = text.data() + text.size();
    const auto result = std::from_chars(text.data(), end, value);
    if (result.ec != std::errc{} || result.ptr != end) {
        throw QueryParseError(token.offset, std::string(expectation));
    }
    return value;
}

MetadataValue numeric(Token token) {
    if (token.text.find_first_of(".eE") == std::string_view::npos) {
        if (token.text.starts_with('-')) {
            return integer<std::int64_t>(token, "signed integer out of range");
        }
        return integer<std::uint64_t>(token, "unsigned integer out of range");
    }

    std::istringstream stream{std::string(token.text)};
    stream.imbue(std::locale::classic());
    double number;
    if (!(stream >> number) || !std::isfinite(number)) {
        throw QueryParseError(token.offset, "real number out of range");
    }
    return number;
}

class Parser {
public:
    explicit Parser(std::string_view text) : lexer_(text), current_(lexer_.next()) {}

    Query parse() {
        auto result = command();
        if (current_.kind == Kind::Semicolon) {
            advance();
        }
        require(Kind::End, "expected the end of the command");
        return result;
    }

private:
    void advance() { current_ = lexer_.next(); }

    bool accept(std::string_view word) {
        if (!keyword(current_, word)) {
            return false;
        }
        advance();
        return true;
    }

    void expect(std::string_view word) {
        if (!accept(word)) {
            throw QueryParseError(current_.offset, "expected " + std::string(word));
        }
    }

    void require(Kind kind, std::string_view message) const {
        if (current_.kind != kind) {
            throw QueryParseError(current_.offset, std::string(message));
        }
    }

    Token take(Kind kind, std::string_view message) {
        require(kind, message);
        const auto token = current_;
        advance();
        return token;
    }

    Query command() {
        if (accept("FIND")) return find();
        if (accept("GET")) return GetQuery{object_id()};
        if (accept("DELETE")) return DeleteQuery{object_id()};
        if (accept("EXPLAIN")) {
            if (accept("FIND")) return ExplainQuery{find()};
            if (accept("GET")) return ExplainQuery{GetQuery{object_id()}};
            throw QueryParseError(current_.offset, "EXPLAIN expects FIND or GET");
        }
        if (accept("HELP")) return AdministrativeCommand::Help;
        if (accept("STATS")) return AdministrativeCommand::Stats;
        if (accept("EXIT")) return AdministrativeCommand::Exit;
        throw QueryParseError(current_.offset, "expected FIND, GET, DELETE, EXPLAIN, HELP, STATS, or EXIT");
    }

    std::uint64_t object_id() {
        constexpr auto message = "expected an unsigned 64-bit object ID";
        return integer<std::uint64_t>(take(Kind::Number, message), message);
    }

    FindQuery find() {
        FindQuery query;
        if (accept("IMAGE")) query.modality = MediaType::Image;
        else if (accept("AUDIO")) query.modality = MediaType::Audio;
        else if (!accept("OBJECT")) throw QueryParseError(current_.offset, "expected IMAGE, AUDIO, or OBJECT");

        if (accept("WHERE")) {
            do {
                query.predicates.push_back(predicate());
            } while (accept("AND"));
        }
        if (accept("SIMILAR")) {
            expect("TO");
            if (current_.kind == Kind::String) {
                const auto token = take(Kind::String, "expected a similarity reference");
                if (token.text.empty()) {
                    throw QueryParseError(token.offset, "similarity reference cannot be empty");
                }
                query.similarity = std::string(token.text);
            } else {
                query.similarity = object_id();
            }
            query.limit = 10;
        }
        if (accept("LIMIT")) {
            constexpr auto message = "expected a nonnegative integer limit";
            query.limit = integer<std::size_t>(take(Kind::Number, message), message);
        }
        if (accept("USING")) {
            query.strategy = strategy();
        }
        return query;
    }

    QueryStrategy strategy() {
        if (accept("AUTO")) return QueryStrategy::Auto;
        if (accept("SCAN")) return QueryStrategy::Scan;
        if (accept("INDEX")) return QueryStrategy::Index;
        if (accept("EXACT")) return QueryStrategy::Exact;
        if (accept("ANN")) return QueryStrategy::Ann;
        if (accept("FILTER_FIRST")) return QueryStrategy::FilterFirst;
        if (accept("VECTOR_FIRST")) return QueryStrategy::VectorFirst;
        throw QueryParseError(current_.offset, "unknown execution strategy");
    }

    MetadataPredicate predicate() {
        const auto attribute = take(Kind::Word, "expected a metadata attribute");
        MetadataPredicate result{std::string(attribute.text), MetadataOperator::Equal};
        if (accept("CONTAINS")) {
            result.operation = MetadataOperator::Contains;
            result.value = std::string(take(Kind::String, "CONTAINS expects a quoted type").text);
        } else if (accept("IS")) {
            result.operation = accept("NOT") ? MetadataOperator::IsNotNull : MetadataOperator::IsNull;
            expect("NULL");
        } else {
            result.operation = comparison();
            result.value = value();
        }
        try {
            validate_metadata_predicate(result);
        } catch (const std::invalid_argument& error) {
            throw QueryParseError(attribute.offset, error.what());
        }
        return result;
    }

    MetadataOperator comparison() {
        const auto op = take(Kind::Comparison, "expected a comparison, CONTAINS, or IS NULL");
        if (op.text == "=") return MetadataOperator::Equal;
        if (op.text == "!=") return MetadataOperator::NotEqual;
        if (op.text == "<") return MetadataOperator::Less;
        if (op.text == "<=") return MetadataOperator::LessEqual;
        if (op.text == ">") return MetadataOperator::Greater;
        return MetadataOperator::GreaterEqual;
    }

    MetadataValue value() {
        if (current_.kind == Kind::String) {
            return std::string(take(Kind::String, "expected string").text);
        }
        if (current_.kind == Kind::Number) {
            return numeric(take(Kind::Number, "expected number"));
        }
        if (accept("TRUE")) return true;
        if (accept("FALSE")) return false;
        throw QueryParseError(current_.offset, "expected a quoted string, number, or boolean");
    }

    Lexer lexer_;
    Token current_;
};

} // namespace

QueryParseError::QueryParseError(std::size_t offset, const std::string& reason)
    : std::runtime_error("At byte " + std::to_string(offset) + ": " + reason), offset_(offset) {}

Query QueryParser::parse(std::string_view command) {
    return Parser(command).parse();
}

} // namespace pokedb

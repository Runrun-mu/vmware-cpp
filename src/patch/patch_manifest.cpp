#include "hotvm/patch_manifest.h"

#include <cctype>
#include <cerrno>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <memory>
#include <mutex>
#include <stdexcept>
#include <string>
#include <string_view>
#include <unordered_map>
#include <utility>

#include "hotvm/function_patch.h"
#include "hotvm/wrapper_table.h"

namespace hotvm {
namespace {

struct JsonValue {
  enum class Type {
    kNull,
    kBool,
    kNumber,
    kString,
    kArray,
    kObject,
  };

  Type type{Type::kNull};
  bool bool_value{false};
  double number_value{0.0};
  std::string string_value;
  std::vector<JsonValue> array_value;
  std::unordered_map<std::string, JsonValue> object_value;
};

class JsonParser {
 public:
  explicit JsonParser(std::string_view text) : text_(text) {}

  JsonValue Parse() {
    SkipWhitespace();
    JsonValue out = ParseValue();
    SkipWhitespace();
    if (!Eof()) {
      Error("trailing characters after valid json");
    }
    return out;
  }

 private:
  JsonValue ParseValue() {
    SkipWhitespace();
    if (Eof()) {
      Error("unexpected eof");
    }
    const char c = Peek();
    if (c == '{') {
      return ParseObject();
    }
    if (c == '[') {
      return ParseArray();
    }
    if (c == '"') {
      JsonValue out;
      out.type = JsonValue::Type::kString;
      out.string_value = ParseString();
      return out;
    }
    if (c == 't' || c == 'f') {
      return ParseBool();
    }
    if (c == 'n') {
      return ParseNull();
    }
    if (c == '-' || std::isdigit(static_cast<unsigned char>(c))) {
      return ParseNumber();
    }
    Error("invalid value token");
    return JsonValue{};
  }

  JsonValue ParseObject() {
    JsonValue out;
    out.type = JsonValue::Type::kObject;

    Consume('{');
    SkipWhitespace();
    if (TryConsume('}')) {
      return out;
    }

    while (true) {
      SkipWhitespace();
      if (Peek() != '"') {
        Error("object key must be string");
      }
      std::string key = ParseString();
      SkipWhitespace();
      Consume(':');
      SkipWhitespace();
      JsonValue value = ParseValue();
      out.object_value.emplace(std::move(key), std::move(value));
      SkipWhitespace();
      if (TryConsume('}')) {
        break;
      }
      Consume(',');
    }

    return out;
  }

  JsonValue ParseArray() {
    JsonValue out;
    out.type = JsonValue::Type::kArray;

    Consume('[');
    SkipWhitespace();
    if (TryConsume(']')) {
      return out;
    }

    while (true) {
      SkipWhitespace();
      out.array_value.push_back(ParseValue());
      SkipWhitespace();
      if (TryConsume(']')) {
        break;
      }
      Consume(',');
    }

    return out;
  }

  std::string ParseString() {
    Consume('"');
    std::string out;
    while (!Eof()) {
      char c = Next();
      if (c == '"') {
        return out;
      }
      if (c == '\\') {
        if (Eof()) {
          Error("unterminated escape sequence");
        }
        const char e = Next();
        switch (e) {
          case '"':
          case '\\':
          case '/':
            out.push_back(e);
            break;
          case 'b':
            out.push_back('\b');
            break;
          case 'f':
            out.push_back('\f');
            break;
          case 'n':
            out.push_back('\n');
            break;
          case 'r':
            out.push_back('\r');
            break;
          case 't':
            out.push_back('\t');
            break;
          default:
            Error("unsupported string escape");
        }
      } else {
        out.push_back(c);
      }
    }
    Error("unterminated string");
    return {};
  }

  JsonValue ParseBool() {
    JsonValue out;
    out.type = JsonValue::Type::kBool;
    if (MatchLiteral("true")) {
      out.bool_value = true;
      return out;
    }
    if (MatchLiteral("false")) {
      out.bool_value = false;
      return out;
    }
    Error("invalid bool literal");
    return out;
  }

  JsonValue ParseNull() {
    JsonValue out;
    out.type = JsonValue::Type::kNull;
    if (!MatchLiteral("null")) {
      Error("invalid null literal");
    }
    return out;
  }

  JsonValue ParseNumber() {
    std::size_t begin = pos_;
    if (Peek() == '-') {
      ++pos_;
    }
    ConsumeDigits();
    if (!Eof() && Peek() == '.') {
      ++pos_;
      ConsumeDigits();
    }
    if (!Eof() && (Peek() == 'e' || Peek() == 'E')) {
      ++pos_;
      if (!Eof() && (Peek() == '+' || Peek() == '-')) {
        ++pos_;
      }
      ConsumeDigits();
    }

    std::string token(text_.substr(begin, pos_ - begin));
    char* end = nullptr;
    errno = 0;
    const double parsed = std::strtod(token.c_str(), &end);
    if (errno != 0 || end == token.c_str() || *end != '\0') {
      Error("invalid number");
    }

    JsonValue out;
    out.type = JsonValue::Type::kNumber;
    out.number_value = parsed;
    return out;
  }

  void ConsumeDigits() {
    if (Eof() || !std::isdigit(static_cast<unsigned char>(Peek()))) {
      Error("digit expected");
    }
    while (!Eof() && std::isdigit(static_cast<unsigned char>(Peek()))) {
      ++pos_;
    }
  }

  bool MatchLiteral(std::string_view lit) {
    if (text_.substr(pos_, lit.size()) == lit) {
      pos_ += lit.size();
      return true;
    }
    return false;
  }

  bool TryConsume(char expected) {
    if (!Eof() && Peek() == expected) {
      ++pos_;
      return true;
    }
    return false;
  }

  void Consume(char expected) {
    if (Eof() || Peek() != expected) {
      Error(std::string("expected '") + expected + "'");
    }
    ++pos_;
  }

  void SkipWhitespace() {
    while (!Eof() && std::isspace(static_cast<unsigned char>(Peek()))) {
      ++pos_;
    }
  }

  char Peek() const { return text_[pos_]; }

  char Next() { return text_[pos_++]; }

  bool Eof() const { return pos_ >= text_.size(); }

  [[noreturn]] void Error(const std::string& msg) const {
    throw std::runtime_error("json parse error at offset " + std::to_string(pos_) + ": " + msg);
  }

  std::string_view text_;
  std::size_t pos_{0};
};

const JsonValue& RequiredObjectField(const JsonValue& obj, const std::string& key) {
  if (obj.type != JsonValue::Type::kObject) {
    throw std::runtime_error("json root is not an object");
  }
  auto it = obj.object_value.find(key);
  if (it == obj.object_value.end()) {
    throw std::runtime_error("missing required field: " + key);
  }
  return it->second;
}

const JsonValue* OptionalObjectField(const JsonValue& obj, const std::string& key) {
  if (obj.type != JsonValue::Type::kObject) {
    throw std::runtime_error("json value is not an object");
  }
  auto it = obj.object_value.find(key);
  if (it == obj.object_value.end()) {
    return nullptr;
  }
  return &it->second;
}

std::uint32_t AsU32(const JsonValue& v, const std::string& key) {
  if (v.type != JsonValue::Type::kNumber) {
    throw std::runtime_error("field '" + key + "' must be number");
  }
  if (v.number_value < 0.0 || v.number_value > static_cast<double>(std::numeric_limits<std::uint32_t>::max())) {
    throw std::runtime_error("field '" + key + "' out of u32 range");
  }
  return static_cast<std::uint32_t>(v.number_value);
}

std::int64_t AsI64(const JsonValue& v, const std::string& key) {
  if (v.type != JsonValue::Type::kNumber) {
    throw std::runtime_error("field '" + key + "' must be number");
  }
  if (v.number_value < static_cast<double>(std::numeric_limits<std::int64_t>::min()) ||
      v.number_value > static_cast<double>(std::numeric_limits<std::int64_t>::max())) {
    throw std::runtime_error("field '" + key + "' out of i64 range");
  }
  return static_cast<std::int64_t>(v.number_value);
}

std::string AsString(const JsonValue& v, const std::string& key) {
  if (v.type != JsonValue::Type::kString) {
    throw std::runtime_error("field '" + key + "' must be string");
  }
  return v.string_value;
}

ArgKind ParseArgKind(const std::string& s) {
  if (s == "i64") {
    return ArgKind::kI64;
  }
  if (s == "f64") {
    return ArgKind::kF64;
  }
  if (s == "ptr") {
    return ArgKind::kPtr;
  }
  throw std::runtime_error("unsupported arg kind: " + s);
}

RetKind ParseRetKind(const std::string& s) {
  if (s == "void") {
    return RetKind::kVoid;
  }
  if (s == "i64") {
    return RetKind::kI64;
  }
  if (s == "f64") {
    return RetKind::kF64;
  }
  if (s == "ptr") {
    return RetKind::kPtr;
  }
  if (s == "struct_by_reg") {
    return RetKind::kStructByReg;
  }
  if (s == "struct_by_ref") {
    return RetKind::kStructByRef;
  }
  throw std::runtime_error("unsupported ret kind: " + s);
}

CallConv ParseCallConv(const std::string& s) {
  if (s == "aapcs64") {
    return CallConv::kAapcs64;
  }
  throw std::runtime_error("unsupported calling convention: " + s);
}

std::string ReadFile(const std::string& path) {
  std::ifstream in(path);
  if (!in) {
    throw std::runtime_error("failed to open json file: " + path);
  }
  return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::mutex g_bind_mu;
std::vector<std::unique_ptr<BindInfo>> g_owned_bindings;

}  // namespace

PatchManifest LoadPatchManifestFromJson(const std::string& path) {
  const std::string text = ReadFile(path);
  JsonParser parser(text);
  const JsonValue root = parser.Parse();

  PatchManifest manifest;

  if (const JsonValue* patches = OptionalObjectField(root, "patches")) {
    if (patches->type != JsonValue::Type::kArray) {
      throw std::runtime_error("'patches' must be an array");
    }

    for (const JsonValue& item : patches->array_value) {
      if (item.type != JsonValue::Type::kObject) {
        throw std::runtime_error("patch entry must be object");
      }

      PatchEntry entry;
      entry.target_func_id = AsU32(RequiredObjectField(item, "target_func_id"), "target_func_id");
      entry.bind.func_id = AsU32(RequiredObjectField(item, "vm_func_id"), "vm_func_id");
      entry.bind.frame_size = AsU32(RequiredObjectField(item, "frame_size"), "frame_size");
      entry.bind.flags = AsU32(RequiredObjectField(item, "flags"), "flags");
      entry.bind.call_conv = ParseCallConv(AsString(RequiredObjectField(item, "call_conv"), "call_conv"));

      const JsonValue& arg_layout = RequiredObjectField(item, "arg_layout");
      if (arg_layout.type != JsonValue::Type::kArray) {
        throw std::runtime_error("'arg_layout' must be an array");
      }
      if (arg_layout.array_value.size() > kMaxArgs) {
        throw std::runtime_error("arg_layout exceeds kMaxArgs");
      }
      entry.bind.arg_count = static_cast<std::uint32_t>(arg_layout.array_value.size());
      for (std::size_t i = 0; i < arg_layout.array_value.size(); ++i) {
        entry.bind.arg_layout[i] = ParseArgKind(AsString(arg_layout.array_value[i], "arg_layout[]"));
      }

      entry.bind.ret_layout = ParseRetKind(AsString(RequiredObjectField(item, "ret_layout"), "ret_layout"));

      if (const JsonValue* this_adjust = OptionalObjectField(item, "this_adjust")) {
        entry.this_adjust = AsI64(*this_adjust, "this_adjust");
      }

      manifest.patches.push_back(entry);
    }
  }

  if (const JsonValue* rollbacks = OptionalObjectField(root, "rollbacks")) {
    if (rollbacks->type != JsonValue::Type::kArray) {
      throw std::runtime_error("'rollbacks' must be an array");
    }
    for (const JsonValue& item : rollbacks->array_value) {
      manifest.rollbacks.push_back(AsU32(item, "rollbacks[]"));
    }
  }

  return manifest;
}

AppliedPatchResult ApplyPatchManifest(const PatchManifest& manifest) {
  AppliedPatchResult result;

  for (const PatchEntry& entry : manifest.patches) {
    auto bind_copy = std::make_unique<BindInfo>(entry.bind);
    const BindInfo* bind_ptr = bind_copy.get();

    WrapperId wid = 0;
    {
      std::lock_guard<std::mutex> lock(g_bind_mu);
      wid = WrapperTable::Instance().Allocate(bind_ptr, entry.this_adjust);
      g_owned_bindings.push_back(std::move(bind_copy));
    }

    FunctionPatchTable::Instance().PatchToWrapper(entry.target_func_id, wid);
    result.allocated_wrappers.push_back(wid);
  }

  for (FuncId id : manifest.rollbacks) {
    FunctionPatchTable::Instance().Rollback(id);
  }

  return result;
}

AppliedPatchResult ApplyPatchManifestFromJson(const std::string& path) {
  return ApplyPatchManifest(LoadPatchManifestFromJson(path));
}

}  // namespace hotvm


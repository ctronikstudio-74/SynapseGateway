#include "gateway/core/x402_adapter.h"

#include <cctype>
#include <cmath>
#include <cstdint>
#include <exception>
#include <initializer_list>
#include <string>
#include <string_view>

namespace gateway::core {
namespace {

constexpr char kAlphabet[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

std::string trimCopy(std::string_view value) {
    std::size_t start = 0;
    while (start < value.size() && std::isspace(static_cast<unsigned char>(value[start])) != 0) {
        ++start;
    }
    std::size_t end = value.size();
    while (end > start && std::isspace(static_cast<unsigned char>(value[end - 1])) != 0) {
        --end;
    }
    return std::string(value.substr(start, end - start));
}

bool looksLikeTxHash(std::string_view value) {
    if (value.size() < 4 || value[0] != '0' || (value[1] != 'x' && value[1] != 'X')) {
        return false;
    }
    for (std::size_t index = 2; index < value.size(); ++index) {
        const char character = value[index];
        const bool hex = (character >= '0' && character <= '9') || (character >= 'a' && character <= 'f') ||
                         (character >= 'A' && character <= 'F');
        if (!hex) {
            return false;
        }
    }
    return true;
}

std::optional<nlohmann::json> parseJsonObject(std::string_view text) {
    const nlohmann::json parsed = nlohmann::json::parse(text, nullptr, false);
    if (!parsed.is_object()) {
        return std::nullopt;
    }
    return std::optional<nlohmann::json>{parsed};
}

std::string jsonString(const nlohmann::json& object, std::initializer_list<const char*> keys) {
    for (const char* key : keys) {
        if (object.contains(key) && object.at(key).is_string()) {
            return object.at(key).get<std::string>();
        }
        if (object.contains(key) && object.at(key).is_number_unsigned()) {
            return std::to_string(object.at(key).get<std::uint64_t>());
        }
        if (object.contains(key) && object.at(key).is_number_integer()) {
            return std::to_string(object.at(key).get<std::int64_t>());
        }
    }
    return {};
}

std::uint64_t jsonUint(const nlohmann::json& object, std::initializer_list<const char*> keys) {
    for (const char* key : keys) {
        if (!object.contains(key)) {
            continue;
        }
        if (object.at(key).is_number_unsigned()) {
            return object.at(key).get<std::uint64_t>();
        }
        if (object.at(key).is_number_integer()) {
            const auto value = object.at(key).get<std::int64_t>();
            return value < 0 ? 0 : static_cast<std::uint64_t>(value);
        }
        if (object.at(key).is_string()) {
            try {
                return static_cast<std::uint64_t>(std::stoull(object.at(key).get<std::string>()));
            } catch (const std::exception&) {
            }
        }
    }
    return 0;
}

std::optional<std::string> authorizationFromObject(const nlohmann::json& object) {
    const nlohmann::json* payload = &object;
    if (object.contains("payload") && object.at("payload").is_object()) {
        payload = &object.at("payload");
    }
    const nlohmann::json* authorization = payload;
    if (payload->contains("authorization") && payload->at("authorization").is_object()) {
        authorization = &payload->at("authorization");
    } else if (object.contains("authorization") && object.at("authorization").is_object()) {
        authorization = &object.at("authorization");
    }
    const std::string to = jsonString(*authorization, {"to"});
    const std::string value = jsonString(*authorization, {"value"});
    const std::string nonce = jsonString(*authorization, {"nonce"});
    std::string signature = jsonString(*authorization, {"signature"});
    if (signature.empty()) {
        signature = jsonString(*payload, {"signature"});
    }
    if (to.empty() || value.empty() || nonce.empty() || signature.empty()) {
        return std::nullopt;
    }
    nlohmann::json mapped = {{"to", to},
                             {"value", value},
                             {"valid_after", jsonUint(*authorization, {"valid_after", "validAfter"})},
                             {"valid_before", jsonUint(*authorization, {"valid_before", "validBefore"})},
                             {"nonce", nonce},
                             {"signature", signature}};
    return mapped.dump();
}

std::optional<std::string> txHashFromObject(const nlohmann::json& object) {
    const std::string direct = jsonString(object, {"txHash", "tx_hash", "transaction", "transactionHash"});
    if (looksLikeTxHash(direct)) {
        return direct;
    }
    if (object.contains("payload") && object.at("payload").is_object()) {
        const std::string nested = jsonString(object.at("payload"), {"txHash", "tx_hash", "transaction", "transactionHash"});
        if (looksLikeTxHash(nested)) {
            return nested;
        }
    }
    return std::nullopt;
}

void applyDecoded(PresentedPayment& presented, std::string_view raw) {
    const std::string text = trimCopy(raw);
    if (text.empty()) {
        return;
    }
    if (looksLikeTxHash(text) || (text.rfind("0x", 0) == 0 || text.rfind("0X", 0) == 0)) {
        if (!presented.tx_hash) {
            presented.tx_hash = text;
        }
        return;
    }
    std::optional<nlohmann::json> object = parseJsonObject(text);
    if (!object) {
        if (const auto decoded = decodeBase64(text)) {
            const std::string decoded_text = trimCopy(*decoded);
            object = parseJsonObject(decoded_text);
            if (!object && !decoded_text.empty() && !presented.tx_hash && decoded_text.front() != '{') {
                presented.tx_hash = decoded_text;
                return;
            }
        }
    }
    if (!object) {
        if (!presented.tx_hash) {
            presented.tx_hash = text;
        }
        return;
    }
    if (!presented.authorization_json) {
        presented.authorization_json = authorizationFromObject(*object);
    }
    if (!presented.tx_hash) {
        presented.tx_hash = txHashFromObject(*object);
    }
}

}  // namespace

std::string encodeBase64(std::string_view bytes) {
    std::string out;
    out.reserve(((bytes.size() + 2) / 3) * 4);
    std::size_t index = 0;
    while (index + 2 < bytes.size()) {
        const auto a = static_cast<unsigned char>(bytes[index++]);
        const auto b = static_cast<unsigned char>(bytes[index++]);
        const auto c = static_cast<unsigned char>(bytes[index++]);
        out.push_back(kAlphabet[a >> 2]);
        out.push_back(kAlphabet[((a & 0x03) << 4) | (b >> 4)]);
        out.push_back(kAlphabet[((b & 0x0f) << 2) | (c >> 6)]);
        out.push_back(kAlphabet[c & 0x3f]);
    }
    if (index < bytes.size()) {
        const auto a = static_cast<unsigned char>(bytes[index++]);
        out.push_back(kAlphabet[a >> 2]);
        if (index < bytes.size()) {
            const auto b = static_cast<unsigned char>(bytes[index]);
            out.push_back(kAlphabet[((a & 0x03) << 4) | (b >> 4)]);
            out.push_back(kAlphabet[(b & 0x0f) << 2]);
            out.push_back('=');
        } else {
            out.push_back(kAlphabet[(a & 0x03) << 4]);
            out.push_back('=');
            out.push_back('=');
        }
    }
    return out;
}

std::optional<std::string> decodeBase64(std::string_view text) {
    auto decode_char = [](unsigned char character) -> int {
        if (character >= 'A' && character <= 'Z') {
            return character - 'A';
        }
        if (character >= 'a' && character <= 'z') {
            return character - 'a' + 26;
        }
        if (character >= '0' && character <= '9') {
            return character - '0' + 52;
        }
        if (character == '+' || character == '-') {
            return 62;
        }
        if (character == '/' || character == '_') {
            return 63;
        }
        return -1;
    };

    std::string cleaned;
    cleaned.reserve(text.size());
    for (const unsigned char character : text) {
        if (std::isspace(character) != 0) {
            continue;
        }
        cleaned.push_back(static_cast<char>(character));
    }
    if (cleaned.empty() || cleaned.size() % 4 == 1) {
        return std::nullopt;
    }
    while (cleaned.size() % 4 != 0) {
        cleaned.push_back('=');
    }

    std::string out;
    out.reserve((cleaned.size() / 4) * 3);
    for (std::size_t index = 0; index < cleaned.size(); index += 4) {
        const int a = decode_char(static_cast<unsigned char>(cleaned[index]));
        const int b = decode_char(static_cast<unsigned char>(cleaned[index + 1]));
        if (a < 0 || b < 0) {
            return std::nullopt;
        }
        out.push_back(static_cast<char>((a << 2) | (b >> 4)));
        if (cleaned[index + 2] == '=') {
            break;
        }
        const int c = decode_char(static_cast<unsigned char>(cleaned[index + 2]));
        if (c < 0) {
            return std::nullopt;
        }
        out.push_back(static_cast<char>(((b & 0x0f) << 4) | (c >> 2)));
        if (cleaned[index + 3] == '=') {
            break;
        }
        const int d = decode_char(static_cast<unsigned char>(cleaned[index + 3]));
        if (d < 0) {
            return std::nullopt;
        }
        out.push_back(static_cast<char>(((c & 0x03) << 6) | d));
    }
    return out;
}

PresentedPayment readPresentedPayment(const std::vector<HttpHeader>& headers) {
    PresentedPayment presented;
    if (const auto tx_hash = headerValue(headers, "X-Payment-Tx")) {
        if (!tx_hash->empty()) {
            presented.tx_hash = *tx_hash;
        }
    }
    if (const auto authorization = headerValue(headers, "X-Payment-Authorization")) {
        if (!authorization->empty()) {
            presented.authorization_json = *authorization;
        }
    }
    if (const auto alias = headerValue(headers, "x-402-payment")) {
        applyDecoded(presented, *alias);
    }
    if (const auto signature = headerValue(headers, "PAYMENT-SIGNATURE")) {
        applyDecoded(presented, *signature);
    }
    return presented;
}

std::string amountBaseUnits(double price_usdc, std::uint32_t decimals) {
    if (!std::isfinite(price_usdc) || price_usdc <= 0.0) {
        return "0";
    }
    long double scale = 1.0L;
    for (std::uint32_t index = 0; index < decimals; ++index) {
        scale *= 10.0L;
    }
    const auto units = static_cast<unsigned long long>(std::llround(static_cast<long double>(price_usdc) * scale));
    return std::to_string(units);
}

nlohmann::json paymentRequiredBody(const PaymentChallenge& challenge) {
    const std::string amount = amountBaseUnits(challenge.price_usdc, challenge.asset_decimals);
    return nlohmann::json{{"error", "payment required"},
                          {"protocol", "x402"},
                          {"price_usdc", challenge.price_usdc},
                          {"amount", amount},
                          {"asset", challenge.asset},
                          {"asset_contract", challenge.asset_contract},
                          {"payTo", challenge.payment_wallet},
                          {"payment_wallet", challenge.payment_wallet},
                          {"network", challenge.network},
                          {"transaction_reference", challenge.transaction_reference},
                          {"expires_at_unix", challenge.expires_at_unix},
                          {"payment_header", "X-Payment-Tx"},
                          {"payment_header_aliases", nlohmann::json::array({"x-402-payment", "PAYMENT-SIGNATURE"})},
                          {"quote_header", "X-Payment-Reference"}};
}

std::string paymentRequiredHeader(const PaymentChallenge& challenge) {
    const std::string amount = amountBaseUnits(challenge.price_usdc, challenge.asset_decimals);
    nlohmann::json accept = {{"scheme", "exact"},
                             {"network", challenge.network},
                             {"maxAmountRequired", amount},
                             {"resource", challenge.resource},
                             {"description", "SynapseGateway paid route"},
                             {"mimeType", "application/json"},
                             {"payTo", challenge.payment_wallet},
                             {"maxTimeoutSeconds", 900},
                             {"asset", challenge.asset_contract.empty() ? challenge.asset : challenge.asset_contract},
                             {"extra", {{"name", "USD Coin"}, {"version", "2"}}}};
    nlohmann::json payload = {{"x402Version", 1}, {"error", "payment required"}, {"accepts", nlohmann::json::array({accept})}};
    return encodeBase64(payload.dump());
}

}  // namespace gateway::core

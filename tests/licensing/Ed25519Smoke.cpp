#include "../../third_party/ed25519/src/ed25519.h"
#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>

template <size_t N>
std::array<unsigned char, N> decode (const char* hex)
{
    std::array<unsigned char, N> bytes {};
    const auto digit = [] (char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (size_t i = 0; i < N; ++i)
        bytes[i] = static_cast<unsigned char> (digit (hex[i * 2]) * 16 + digit (hex[i * 2 + 1]));
    return bytes;
}

int main()
{
    // RFC 8032 section 7.1, Ed25519 test 1 (empty message).
    const auto seed = decode<32> ("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60");
    const auto expectedPublic = decode<32> ("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a");
    const auto expectedSignature = decode<64> (
        "e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e06522490155"
        "5fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b");
    std::array<unsigned char, 32> publicKey {};
    std::array<unsigned char, 64> privateKey {}, signature {};
    ed25519_create_keypair (publicKey.data(), privateKey.data(), seed.data());
    const unsigned char empty[] { 0 };
    ed25519_sign (signature.data(), empty, 0, publicKey.data(), privateKey.data());
    if (publicKey != expectedPublic || signature != expectedSignature
        || ed25519_verify (signature.data(), empty, 0, publicKey.data()) != 1)
    {
        std::fputs ("Ed25519 RFC 8032 vector failed\n", stderr);
        return 1;
    }
    signature[0] ^= 1;
    if (ed25519_verify (signature.data(), empty, 0, publicKey.data()) != 0)
    {
        std::fputs ("Tampered signature was accepted\n", stderr);
        return 1;
    }
    // Same signed certificate bytes are verified by the Madison server test.
    std::ifstream fixture (std::filesystem::path (__FILE__).parent_path() / "fixtures/v1.json");
    const std::string json ((std::istreambuf_iterator<char> (fixture)), std::istreambuf_iterator<char>());
    const auto field = [&json] (const char* name) {
        const auto key = std::string ("\"") + name + "\": \"";
        const auto start = json.find (key);
        if (start == std::string::npos) return std::string {};
        const auto value = start + key.size();
        return json.substr (value, json.find ('"', value) - value);
    };
    const auto payloadHex = field ("payloadHex");
    const auto fixturePublic = field ("publicKeyHex");
    const auto fixtureSignature = field ("signatureHex");
    if (payloadHex.empty() || fixturePublic.size() != 64 || fixtureSignature.size() != 128 || payloadHex.size() % 2 != 0)
        return 2;
    std::string payload (payloadHex.size() / 2, '\0');
    for (size_t i = 0; i < payload.size(); ++i)
        payload[i] = static_cast<char> (decode<1> (payloadHex.c_str() + i * 2)[0]);
    const auto certPublic = decode<32> (fixturePublic.c_str());
    const auto certSignature = decode<64> (fixtureSignature.c_str());
    if (ed25519_verify (certSignature.data(), reinterpret_cast<const unsigned char*> (payload.data()),
                       payload.size(), certPublic.data()) != 1)
        return 3;
    return 0;
}

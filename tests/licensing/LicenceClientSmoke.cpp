#include "../../packages/licensing/LicenceClient.h"
#include "../../third_party/ed25519/src/ed25519.h"
#include <juce_core/juce_core.h>
#include <array>
#include <cstdio>
#include <iostream>

template <size_t N>
std::array<unsigned char, N> fromHex (const char* text)
{
    std::array<unsigned char, N> bytes {};
    const auto digit = [] (char c) { return c <= '9' ? c - '0' : c - 'a' + 10; };
    for (size_t i = 0; i < N; ++i)
        bytes[i] = static_cast<unsigned char> (digit (text[i * 2]) * 16 + digit (text[i * 2 + 1]));
    return bytes;
}

juce::String base64url (const void* data, size_t size)
{
    return juce::Base64::toBase64 (data, size).replaceCharacter ('+', '-')
        .replaceCharacter ('/', '_').trimCharactersAtEnd ("=");
}

int main (int argc, char** argv)
{
    if (argc < 2 || ! juce::File::isAbsolutePath (
            juce::SystemStats::getEnvironmentVariable ("HYPERREAL_LICENCE_TEST_DIR", {})))
        return 2;
    const juce::String mode (argv[1]);
    if (mode == "unlicensed")
    {
        const auto current = hyperreal::licensing::readStatus();
        if (! static_cast<bool> (current.getProperty ("enforced", false))
            || current.getProperty ("state", {}) != "unactivated") return 21;
        std::puts ("Enforced build reports an unlicensed installation as locked.");
        return 0;
    }
    if (mode == "activate")
    {
        std::string serial;
        if (argc != 2 || ! std::getline (std::cin, serial)
            || hyperreal::licensing::activate (serial).getProperty ("state", {}) != "active")
            return 3;
        if (hyperreal::licensing::readStatus().getProperty ("state", {}) != "active") return 4;
        std::puts ("Native activation and local certificate verification passed.");
        return 0;
    }
    if (mode == "status")
    {
        if (hyperreal::licensing::readStatus().getProperty ("state", {}) != "active") return 5;
        std::puts ("Native offline certificate verification passed.");
        return 0;
    }
    if (mode == "tamper")
    {
        const auto file = juce::File (juce::SystemStats::getEnvironmentVariable ("HYPERREAL_LICENCE_TEST_DIR", {}))
            .getChildFile ("licence-v1.json");
        const auto original = file.loadFileAsString();
        auto record = juce::JSON::parse (original);
        if (! record.isObject()) return 6;
        auto certificate = record.getProperty ("certificate", {});
        if (! certificate.isObject()) return 7;
        certificate.getDynamicObject()->setProperty ("signature", juce::String::repeatedString ("A", 86));
        record.getDynamicObject()->setProperty ("certificate", certificate);
        if (! file.replaceWithText (juce::JSON::toString (record))) return 8;
        const auto rejected = hyperreal::licensing::readStatus().getProperty ("state", {}) == "invalid";
        if (! file.replaceWithText (original)) return 9;
        if (! rejected || hyperreal::licensing::readStatus().getProperty ("state", {}) != "active") return 10;
        std::puts ("Native verifier rejected a tampered certificate.");
        return 0;
    }
    if (mode == "copy" || mode == "rotate")
    {
        const auto file = juce::File (juce::SystemStats::getEnvironmentVariable ("HYPERREAL_LICENCE_TEST_DIR", {}))
            .getChildFile ("licence-v1.json");
        const auto original = file.loadFileAsString();
        auto record = juce::JSON::parse (original);
        if (! record.isObject()) return 12;
        if (mode == "copy")
        {
            record.getDynamicObject()->setProperty ("publicKey", juce::String::repeatedString ("A", 43));
            if (! file.replaceWithText (juce::JSON::toString (record))) return 13;
            const auto rejected = hyperreal::licensing::readStatus().getProperty ("state", {}) == "invalid";
            if (! file.replaceWithText (original) || ! rejected) return 14;
        }
        else
        {
            auto certificate = record.getProperty ("certificate", {});
            if (! certificate.isObject()) return 15;
            auto encoded = certificate.getProperty ("payload", {}).toString()
                .replaceCharacter ('-', '+').replaceCharacter ('_', '/');
            while (encoded.length() % 4 != 0) encoded += "=";
            juce::MemoryOutputStream decoded;
            if (! juce::Base64::convertFromBase64 (decoded, encoded)) return 16;
            auto payload = juce::JSON::parse (juce::String::fromUTF8 (
                static_cast<const char*> (decoded.getData()), static_cast<int> (decoded.getDataSize())));
            if (! payload.isObject()) return 16;
            payload.getDynamicObject()->setProperty ("keyId", "fixture-v1");
            const auto bytes = juce::JSON::toString (payload, true);
            const auto seed = fromHex<32> ("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60");
            std::array<unsigned char, 32> publicKey {};
            std::array<unsigned char, 64> privateKey {}, signature {};
            ed25519_create_keypair (publicKey.data(), privateKey.data(), seed.data());
            ed25519_sign (signature.data(), reinterpret_cast<const unsigned char*> (bytes.toRawUTF8()),
                          bytes.getNumBytesAsUTF8(), publicKey.data(), privateKey.data());
            certificate.getDynamicObject()->setProperty ("payload", base64url (bytes.toRawUTF8(), bytes.getNumBytesAsUTF8()));
            certificate.getDynamicObject()->setProperty ("signature", base64url (signature.data(), signature.size()));
            record.getDynamicObject()->setProperty ("certificate", certificate);
            if (! file.replaceWithText (juce::JSON::toString (record))) return 17;
            const auto accepted = hyperreal::licensing::readStatus().getProperty ("state", {}) == "active";
            payload.getDynamicObject()->setProperty ("keyId", "unknown-key");
            const auto wrongBytes = juce::JSON::toString (payload, true);
            ed25519_sign (signature.data(), reinterpret_cast<const unsigned char*> (wrongBytes.toRawUTF8()),
                          wrongBytes.getNumBytesAsUTF8(), publicKey.data(), privateKey.data());
            certificate.getDynamicObject()->setProperty ("payload", base64url (wrongBytes.toRawUTF8(), wrongBytes.getNumBytesAsUTF8()));
            certificate.getDynamicObject()->setProperty ("signature", base64url (signature.data(), signature.size()));
            if (! file.replaceWithText (juce::JSON::toString (record))) return 18;
            const auto rejected = hyperreal::licensing::readStatus().getProperty ("state", {}) == "invalid";
            if (! file.replaceWithText (original) || ! accepted || ! rejected) return 19;
        }
        if (hyperreal::licensing::readStatus().getProperty ("state", {}) != "active") return 20;
        std::puts ("Native copied-key or rotated-key check passed.");
        return 0;
    }
    return 11;
}

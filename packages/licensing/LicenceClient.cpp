#include "LicenceClient.h"
#include "../../third_party/ed25519/src/ed25519.h"
#include <array>
#include <cstring>
#if JUCE_WINDOWS
 #include <windows.h>
 #include <dpapi.h>
 #include <bcrypt.h>
#endif

#ifndef HYPERREAL_ACTIVATION_URL
 #define HYPERREAL_ACTIVATION_URL "http://localhost:3000/api/licensing/v1/activate"
#endif
#ifndef HYPERREAL_PORTAL_URL
 #define HYPERREAL_PORTAL_URL "http://localhost:3000/account"
#endif
#ifndef HYPERREAL_ENFORCE_LICENCE
 #define HYPERREAL_ENFORCE_LICENCE 0
#endif
#ifndef HYPERREAL_TRUSTED_KEY_ID_1
 #define HYPERREAL_TRUSTED_KEY_ID_1 "dev-2026-12"
 #define HYPERREAL_TRUSTED_KEY_HEX_1 "566ceb25d067f3ae74cc9b0745ec7fced64c6db8f89d803aa577ec94a26d79ce"
 #define HYPERREAL_TRUSTED_KEY_ID_2 ""
 #define HYPERREAL_TRUSTED_KEY_HEX_2 ""
#endif

namespace hyperreal::licensing
{
namespace
{
constexpr auto product = "hyperreal";
bool trustedKey (const juce::String& keyId, std::array<unsigned char, 32>& output)
{
    const std::array<std::pair<juce::String, juce::String>, 2> keys {{
        { HYPERREAL_TRUSTED_KEY_ID_1, HYPERREAL_TRUSTED_KEY_HEX_1 },
        { HYPERREAL_TRUSTED_KEY_ID_2, HYPERREAL_TRUSTED_KEY_HEX_2 }
    }};
    for (const auto& [id, hex] : keys)
    {
        if (id.isEmpty() || id != keyId || hex.length() != 64
            || ! hex.containsOnly ("0123456789abcdefABCDEF")) continue;
        for (size_t i = 0; i < output.size(); ++i)
            output[i] = static_cast<unsigned char> (hex.substring (static_cast<int> (i * 2),
                static_cast<int> (i * 2 + 2)).getHexValue32());
        return true;
    }
    return false;
}

juce::var status (const juce::String& state, const juce::String& message,
                  const juce::String& installation = {}, const juce::String& issuedAt = {})
{
    auto* object = new juce::DynamicObject();
    object->setProperty ("state", state);
    object->setProperty ("message", message);
    object->setProperty ("product", product);
    object->setProperty ("installation", installation);
    object->setProperty ("issuedAt", issuedAt);
    object->setProperty ("enforced", HYPERREAL_ENFORCE_LICENCE != 0);
    return juce::var (object);
}

juce::File licenceFile()
{
#if defined(HYPERREAL_LICENCE_TEST_STORAGE)
    const auto testDirectory = juce::SystemStats::getEnvironmentVariable ("HYPERREAL_LICENCE_TEST_DIR", {});
    if (juce::File::isAbsolutePath (testDirectory))
        return juce::File (testDirectory).getChildFile ("licence-v1.json");
#endif
    return juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory)
        .getChildFile ("Madison Machine").getChildFile ("HYPERREAL").getChildFile ("licence-v1.json");
}

juce::String toBase64Url (const void* data, size_t size)
{
    return juce::Base64::toBase64 (data, size).replaceCharacter ('+', '-')
        .replaceCharacter ('/', '_').trimCharactersAtEnd ("=");
}

bool fromBase64Url (juce::String value, juce::MemoryBlock& output, size_t expected = 0)
{
    if (value.isEmpty() || value.containsAnyOf (" \t\r\n")) return false;
    value = value.replaceCharacter ('-', '+').replaceCharacter ('_', '/');
    while (value.length() % 4 != 0) value += "=";
    juce::MemoryOutputStream stream;
    if (! juce::Base64::convertFromBase64 (stream, value)) return false;
    output = stream.getMemoryBlock();
    return expected == 0 || output.getSize() == expected;
}

bool save (const juce::var& value)
{
    const auto file = licenceFile();
    if (! file.getParentDirectory().createDirectory().wasOk()) return false;
    juce::TemporaryFile temporary (file);
    return temporary.getFile().replaceWithText (juce::JSON::toString (value), false, false, "\n")
        && temporary.overwriteTargetFileWithTemporary();
}

juce::var load()
{
    const auto file = licenceFile();
    if (! file.existsAsFile() || file.getSize() > 16384) return {};
    return juce::JSON::parse (file);
}

bool protectKey (const unsigned char* key, juce::String& output)
{
#if JUCE_WINDOWS
    DATA_BLOB input { 64, const_cast<BYTE*> (key) }, protectedData {};
    if (! CryptProtectData (&input, L"HYPERREAL installation key", nullptr, nullptr, nullptr,
                            CRYPTPROTECT_UI_FORBIDDEN, &protectedData)) return false;
    output = toBase64Url (protectedData.pbData, protectedData.cbData);
    LocalFree (protectedData.pbData);
    return true;
#else
    juce::ignoreUnused (key, output);
    return false;
#endif
}

bool unprotectKey (const juce::String& encoded, std::array<unsigned char, 64>& output)
{
#if JUCE_WINDOWS
    juce::MemoryBlock inputBytes;
    if (! fromBase64Url (encoded, inputBytes) || inputBytes.getSize() > 1024) return false;
    DATA_BLOB input { static_cast<DWORD> (inputBytes.getSize()),
                      static_cast<BYTE*> (inputBytes.getData()) }, plain {};
    if (! CryptUnprotectData (&input, nullptr, nullptr, nullptr, nullptr,
                              CRYPTPROTECT_UI_FORBIDDEN, &plain)) return false;
    const auto valid = plain.cbData == output.size();
    if (valid) std::memcpy (output.data(), plain.pbData, output.size());
    SecureZeroMemory (plain.pbData, plain.cbData);
    LocalFree (plain.pbData);
    return valid;
#else
    juce::ignoreUnused (encoded, output);
    return false;
#endif
}

bool makeInstallation (juce::var& record, std::array<unsigned char, 32>& publicKey,
                       std::array<unsigned char, 64>& privateKey)
{
    if (record.isObject())
    {
        juce::MemoryBlock decoded;
        if (! fromBase64Url (record.getProperty ("publicKey", {}).toString(), decoded, 32)
            || ! unprotectKey (record.getProperty ("protectedKey", {}).toString(), privateKey)) return false;
        std::memcpy (publicKey.data(), decoded.getData(), publicKey.size());
        const unsigned char check[] { 'H','Y','P','E','R','R','E','A','L' };
        unsigned char signature[64] {};
        ed25519_sign (signature, check, sizeof (check), publicKey.data(), privateKey.data());
        return ed25519_verify (signature, check, sizeof (check), publicKey.data()) == 1;
    }
#if JUCE_WINDOWS
    std::array<unsigned char, 32> seed {};
    if (BCryptGenRandom (nullptr, seed.data(), static_cast<ULONG> (seed.size()),
                         BCRYPT_USE_SYSTEM_PREFERRED_RNG) < 0) return false;
    ed25519_create_keypair (publicKey.data(), privateKey.data(), seed.data());
    SecureZeroMemory (seed.data(), seed.size());
    juce::String encrypted;
    if (! protectKey (privateKey.data(), encrypted)) return false;
    auto* object = new juce::DynamicObject();
    object->setProperty ("schemaVersion", 1);
    object->setProperty ("publicKey", toBase64Url (publicKey.data(), publicKey.size()));
    object->setProperty ("protectedKey", encrypted);
    record = juce::var (object);
    return save (record);
#else
    return false;
#endif
}

juce::var verifyLocal (const juce::var& record)
{
    if (! record.isObject()) return status ("unactivated", "No licence is installed. Enter your serial to activate.");
    const auto certificate = record.getProperty ("certificate", {});
    if (! certificate.isObject()) return status ("unactivated", "This installation has no signed licence yet.");
    juce::MemoryBlock payload, signature, localKey;
    if (! fromBase64Url (certificate.getProperty ("payload", {}).toString(), payload)
        || ! fromBase64Url (certificate.getProperty ("signature", {}).toString(), signature, 64)
        || ! fromBase64Url (record.getProperty ("publicKey", {}).toString(), localKey, 32)
        || payload.getSize() > 4096) return status ("invalid", "The saved licence is damaged.");
    const auto decoded = juce::JSON::parse (juce::String::fromUTF8 (
        static_cast<const char*> (payload.getData()), static_cast<int> (payload.getSize())));
    if (! decoded.isObject() || static_cast<int> (decoded.getProperty ("v", 0)) != 1
        || decoded.getProperty ("product", {}).toString() != product
        || decoded.getProperty ("installKey", {}).toString() != record.getProperty ("publicKey", {}).toString()
        || decoded.getProperty ("entitlement", {}).toString().isEmpty()
        || decoded.getProperty ("installation", {}).toString().isEmpty())
        return status ("invalid", "The saved licence does not match this installation.");
    std::array<unsigned char, 32> signingKey {};
    if (! trustedKey (decoded.getProperty ("keyId", {}).toString(), signingKey)
        || ed25519_verify (static_cast<const unsigned char*> (signature.getData()),
                        static_cast<const unsigned char*> (payload.getData()), payload.getSize(),
                        signingKey.data()) != 1)
        return status ("invalid", "The saved licence signature is invalid.");
    std::array<unsigned char, 64> privateKey {};
    if (! unprotectKey (record.getProperty ("protectedKey", {}).toString(), privateKey))
        return status ("invalid", "This licence belongs to another OS user or installation.");
    std::array<unsigned char, 32> publicKey {};
    std::memcpy (publicKey.data(), localKey.getData(), publicKey.size());
    const unsigned char check[] { 'L','O','C','A','L' };
    unsigned char proof[64] {};
    ed25519_sign (proof, check, sizeof (check), publicKey.data(), privateKey.data());
    SecureZeroMemory (privateKey.data(), privateKey.size());
    if (ed25519_verify (proof, check, sizeof (check), publicKey.data()) != 1)
        return status ("invalid", "The installation key is invalid.");
    return status ("active", "Signed licence verified locally. Offline use is available.",
                   decoded.getProperty ("installation", {}).toString(),
                   decoded.getProperty ("issuedAt", {}).toString());
}
}

juce::var readStatus() { return verifyLocal (load()); }

juce::var activate (const juce::String& enteredSerial)
{
#if ! JUCE_WINDOWS
    juce::ignoreUnused (enteredSerial);
    return status ("unavailable", "Activation is not implemented for this platform yet.");
#else
    const auto serial = enteredSerial.trim().toUpperCase().removeCharacters (" -\t\r\n");
    if (! serial.startsWith ("MMH1") || serial.length() != 52
        || ! serial.substring (4).containsOnly ("0123456789ABCDEF"))
        return status ("invalid", "Check the serial and try again.");
    const auto endpoint = juce::String (HYPERREAL_ACTIVATION_URL);
    if (! endpoint.startsWithIgnoreCase ("https://")
        && ! endpoint.startsWithIgnoreCase ("http://localhost:")
        && ! endpoint.startsWithIgnoreCase ("http://127.0.0.1:"))
        return status ("unavailable", "Activation endpoint must use HTTPS.");
    auto record = load();
    std::array<unsigned char, 32> publicKey {};
    std::array<unsigned char, 64> privateKey {};
    if (! makeInstallation (record, publicKey, privateKey))
        return status ("unavailable", "Could not create or unlock this user's installation key.");
    const auto publicText = toBase64Url (publicKey.data(), publicKey.size());
    const auto timestamp = juce::Time::currentTimeMillis();
    const auto message = juce::String ("mm-activate-v1\nhyperreal\n") + publicText + "\n"
        + juce::String (timestamp) + "\n" + serial + "\n";
    unsigned char proof[64] {};
    ed25519_sign (proof, reinterpret_cast<const unsigned char*> (message.toRawUTF8()),
                  static_cast<size_t> (message.getNumBytesAsUTF8()), publicKey.data(), privateKey.data());
    SecureZeroMemory (privateKey.data(), privateKey.size());
    auto* input = new juce::DynamicObject();
    input->setProperty ("product", product);
    input->setProperty ("serial", serial);
    input->setProperty ("installPublicKey", publicText);
    input->setProperty ("proof", toBase64Url (proof, sizeof (proof)));
    input->setProperty ("timestamp", timestamp);
    input->setProperty ("deviceLabel", juce::SystemStats::getComputerName().retainCharacters (
        "abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 ._()-").substring (0, 80));
    int httpStatus = 0;
    auto stream = juce::URL (endpoint).withPOSTData (juce::JSON::toString (juce::var (input)))
        .createInputStream (juce::URL::InputStreamOptions (juce::URL::ParameterHandling::inAddress)
            .withHttpRequestCmd ("POST").withExtraHeaders ("Content-Type: application/json\r\n")
            .withConnectionTimeoutMs (8000).withNumRedirectsToFollow (0).withStatusCode (&httpStatus));
    if (! stream) return status ("unavailable", "Activation service is unreachable. Your existing licence still works offline.");
    const auto response = juce::JSON::parse (stream->readEntireStreamAsString());
    if (httpStatus != 200 || ! response.isObject())
    {
        const auto code = response.getProperty ("code", {}).toString();
        if (code == "device_limit") return status ("invalid", "Two installations are active. Open your account to deactivate one.");
        if (code == "invalid_credentials") return status ("invalid", "The serial or installation proof was rejected.");
        if (code == "entitlement_unavailable") return status ("invalid", "This licence is paused or unavailable. Open your account.");
        if (code == "rate_limited") return status ("unavailable", "Too many attempts. Try again later.");
        return status ("unavailable", "Activation failed. Check your connection and try again.");
    }
    const auto certificate = response.getProperty ("certificate", {});
    record.getDynamicObject()->setProperty ("certificate", certificate);
    const auto verified = verifyLocal (record);
    if (verified.getProperty ("state", {}).toString() != "active") return verified;
    if (! save (record)) return status ("unavailable", "Activation succeeded but the local licence could not be saved.");
    return verified;
#endif
}

bool openPortal() { return juce::URL (HYPERREAL_PORTAL_URL).launchInDefaultBrowser(); }
}

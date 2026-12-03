#pragma once
#include <cstdint>
#include <string>

// Signed licences, shared by every Raz Burg AudioCrafts plugin. No JUCE in here so the
// licence check can be unit-tested on its own (test/LicenceTest.cpp).
//
// The site (functions/api/licence.js in audiocrafts-site) signs a short text with an
// Ed25519 private key that never leaves Cloudflare. The plugin only holds the public key,
// so a licence cannot be forged or edited, a fake "activation server" cannot produce one,
// and copying it to another computer does not work (it names this computer).
//
// Wire format: base64url(payload) "." base64url(64-byte signature over the payload bytes)
// payload = "key=value" lines:
//   v=1                 format version
//   p=<slug>            product (lumen, chroma, gravity, ...)
//   m=<machine>         Activation::thisMachine() of the computer it was issued to
//   u=<user>            short opaque account id (watermark)
//   e=<email>           account email (shown as "Licensed to")
//   t=free|pro          tier
//   i=<unix seconds>    issued at (server clock)
//   x=<unix seconds>    expires (server clock): issued + offline allowance
//   r=<seconds>         ask the site for a fresh licence after this long
namespace rba::licence
{
struct Claims
{
    int version = 0;
    std::string product, machine, user, email, tier;
    std::int64_t issuedAt = 0, expiresAt = 0, refreshAfter = 0;   // seconds
};

// True only when the signature is valid for one of our public keys and the payload parses.
// Does not check product, machine or dates: see isUsable().
bool verify (const std::string& licence, Claims& out);

// verify() plus: right product, right computer, not expired, and the computer's clock
// is not set back before the moment the licence was issued.
bool isUsable (const std::string& licence, const std::string& product, const std::string& machine,
               std::int64_t nowSeconds, Claims& out);

// Building blocks, exposed for tests.
std::string base64UrlDecode (const std::string&);
void sha512 (const std::uint8_t* data, std::size_t size, std::uint8_t out[64]);
bool ed25519Verify (const std::uint8_t signature[64], const std::uint8_t publicKey[32],
                    const std::uint8_t* message, std::size_t size);
} // namespace rba::licence

// Signed-licence checks (shared/rba/Licence.h). Plain C++, no JUCE: runs in CI on every PR.
#include "rba/Licence.h"
#include "fixtures.h"
#include <cstdio>
#include <string>

using namespace rba::licence;
static int failures = 0;
static void expect (bool ok, const char* what)
{
    std::printf ("%s  %s\n", ok ? "ok  " : "FAIL", what);
    failures += ok ? 0 : 1;
}

int main()
{
    std::uint8_t h[64];
    sha512 (reinterpret_cast<const std::uint8_t*> ("abc"), 3, h);
    expect (h[0] == 0xdd && h[1] == 0xaf && h[63] == 0x9f, "SHA-512 known answer");

    Claims c;
    const std::int64_t during = 1801000000, before = 1799000000, after = 1803000000;
    expect (verify (fxValid, c) && c.email == "test@example.com" && c.tier == "pro" && c.refreshAfter == 86400, "valid licence verifies and parses");
    expect (isUsable (fxValid, "licencetest", fxMachine, during, c), "usable for its product and computer");
    expect (! isUsable (fxValid, "gravity", fxMachine, during, c), "rejected for another product");
    expect (! isUsable (fxValid, "licencetest", std::string (40, '1'), during, c), "rejected on another computer");
    expect (! isUsable (fxValid, "licencetest", fxMachine, after, c), "rejected after it expires");
    expect (! isUsable (fxValid, "licencetest", fxMachine, before, c), "rejected when the clock is set back before issue");
    expect (! verify (fxOtherKey, c), "rejected when signed by another key (fake server)");
    expect (! verify (fxNoVersion, c), "rejected with an unknown format version");
    expect (verify (fxExtraKeys, c), "unknown extra fields are ignored");

    std::string edited = fxValid;
    const auto pos = edited.find ('.') - 10;
    edited[pos] = edited[pos] == 'A' ? 'B' : 'A';
    expect (! verify (edited, c), "rejected when the payload is edited");
    std::string sig = fxValid;
    sig.back() = sig.back() == 'A' ? 'B' : 'A';
    expect (! verify (sig, c), "rejected when the signature is edited");
    expect (! verify ("", c) && ! verify ("abc", c) && ! verify ("a.b", c), "rejected garbage");
    expect (! verify (std::string (5000, 'A') + ".x", c), "rejected oversize input");

    std::printf (failures == 0 ? "all passed\n" : "%d failed\n", failures);
    return failures == 0 ? 0 : 1;
}

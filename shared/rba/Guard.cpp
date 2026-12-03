#include "Guard.h"

#if JUCE_MAC
 #include <Security/Security.h>
 #include <dlfcn.h>
#endif

namespace rba
{
namespace
{
    // Apple Developer ID team of Raz Burg AudioCrafts. Release bundles (VST3, AU, and the AAX that
    // PACE wraptool signs with the same identity) must carry a valid signature from this team.
    constexpr auto teamRequirement = "anchor apple generic and certificate leaf[subject.OU] = \"35DNCUKC24\"";

    class SignatureCheck : public juce::Thread
    {
    public:
        explicit SignatureCheck (std::function<void()> onBad) : juce::Thread ("RBA check"), bad (std::move (onBad)) {}
        void run() override
        {
            wait (20000);   // after the host has finished loading plug-ins
            if (! threadShouldExit() && ! Guard::signatureLooksOurs())
                bad();
        }
    private:
        std::function<void()> bad;
    };
}

Guard::Guard()
{
   #if JUCE_MAC && RBA_RELEASE_BUILD
    // The flag is atomic, so the check thread may set it directly.
    signatureCheck = std::make_unique<SignatureCheck> ([this] { flag(); });
    signatureCheck->startThread (juce::Thread::Priority::background);
   #endif
    startTimer (20000);
}

Guard::~Guard()
{
    stopTimer();
    if (signatureCheck != nullptr)
        signatureCheck->stopThread (3000);
}

void Guard::flag()
{
    tampered.store (true, std::memory_order_relaxed);
}

bool Guard::licenceAccepted (const juce::String& licenceText, juce::int64 nowMs)
{
    if (licenceText.isEmpty())
    {
       #ifdef RBA_LEGACY_ACTIVATION_UNTIL
        return nowMs < (juce::int64) RBA_LEGACY_ACTIVATION_UNTIL;   // Activation decides on the old format
       #else
        juce::ignoreUnused (nowMs);
        return false;
       #endif
    }
    licence::Claims claims;
    return licence::isUsable (licenceText.toStdString(), RBA_PRODUCT_SLUG, Activation::thisMachine().toStdString(),
                              nowMs / 1000, claims);
}

bool Guard::signatureLooksOurs()
{
   #if JUCE_MAC
    // The loaded binary of this plug-in (not the host): find the bundle that contains this code.
    Dl_info info {};
    if (dladdr (reinterpret_cast<const void*> (&Guard::signatureLooksOurs), &info) == 0 || info.dli_fname == nullptr)
        return true;   // cannot tell: never punish on doubt
    auto file = juce::File (juce::String::fromUTF8 (info.dli_fname));
    while (file.exists() && ! file.getFileName().endsWithIgnoreCase (".vst3")
           && ! file.getFileName().endsWithIgnoreCase (".component")
           && ! file.getFileName().endsWithIgnoreCase (".aaxplugin")
           && ! file.getFileName().endsWithIgnoreCase (".app"))
    {
        if (file.getParentDirectory() == file)
            return true;
        file = file.getParentDirectory();
    }
    if (! file.isDirectory())
        return true;

    bool ok = true;
    const auto path = file.getFullPathName();
    if (auto url = CFURLCreateFromFileSystemRepresentation (nullptr, (const UInt8*) path.toRawUTF8(),
                                                            (CFIndex) path.getNumBytesAsUTF8(), true))
    {
        SecStaticCodeRef code = nullptr;
        SecRequirementRef requirement = nullptr;
        auto reqText = CFStringCreateWithCString (nullptr, teamRequirement, kCFStringEncodingUTF8);
        if (SecStaticCodeCreateWithPath (url, kSecCSDefaultFlags, &code) == errSecSuccess
            && SecRequirementCreateWithString (reqText, kSecCSDefaultFlags, &requirement) == errSecSuccess)
        {
            const auto status = SecStaticCodeCheckValidity (code, kSecCSCheckAllArchitectures, requirement);
            // Only clear evidence counts: unsigned, modified, or signed by someone else.
            // (Altered/added resources surface as errSecCSResourcesInvalid or
            // errSecCSResourceDirectoryFailed; the per-resource errSecCSResourceAdded/Altered
            // codes are not in the public SDK.)
            ok = ! (status == errSecCSUnsigned || status == errSecCSSignatureFailed
                    || status == errSecCSReqFailed || status == errSecCSBadResource
                    || status == errSecCSResourcesNotSealed || status == errSecCSResourcesNotFound
                    || status == errSecCSResourcesInvalid || status == errSecCSResourceDirectoryFailed);
        }
        if (requirement != nullptr) CFRelease (requirement);
        if (code != nullptr) CFRelease (code);
        if (reqText != nullptr) CFRelease (reqText);
        CFRelease (url);
    }
    return ok;
   #else
    return true;   // Windows bundles are not code-signed with a public certificate yet
   #endif
}

void Guard::timerCallback()
{
    if (tampered.load (std::memory_order_relaxed))
        return;

    const auto t = juce::Time::currentTimeMillis();
    const bool accepted = licenceAccepted (activation->currentLicence(), t);
    const bool activationSaysYes = activation->grant() == expectedGrant;

    // (a) Activation claims "licensed" without a licence that verifies.
    strikes = (activationSaysYes && ! accepted) ? strikes + 1 : 0;
    if (strikes >= 3)
    {
        flag();
        return;
    }

    // (b) Not licensed, gaps enabled, yet no gap was inserted for minutes of audio.
    const auto blocks = gapBlocks.load (std::memory_order_relaxed);
    const auto ms = audioMs.load (std::memory_order_relaxed);
    if (accepted || activationSaysYes || blocks != lastGapBlocks)
    {
        lastGapBlocks = blocks;
        audioMsAtLastGap = ms;
    }
    else if (ms - audioMsAtLastGap > noGapLimitMs)
    {
        flag();
    }
}
} // namespace rba

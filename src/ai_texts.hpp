#pragma once
// Every text of the AI companion that can reach the user, in one list, so that the code and the tests share it. The
// texts are English here and in the workers: the page runtime translates what perow://ai/ shows, ui_i18n::say()
// what the browser draws. {1}, {2} stand for a value. Words of curl, Anthropic or Ollama are only ever such a value.
// Header-only, no platform includes.
#include <cctype>
#include <cstddef>
#include <initializer_list>
#include <string>
#include <vector>

// X(name, where, text). kOnPage: shown by perow://ai/. kDrawn: in a toast. kLabel: a short state or label, which
// takes no full stop.
#define PEROW_AI_TEXTS(X)                                                                                                       \
    /* chat lines and reasons of the service */                                                                                 \
    X(kAnotherLink, kOnPage, "Another subscription request is still running. Try again in a moment.")                           \
    X(kLinked, kOnPage, "Subscription linked. Choose Subscription mode to use it.")                                             \
    X(kSignedOut, kOnPage, "Signed out of the subscription on this device.")                                                    \
    X(kSignInFirst, kOnPage | kDrawn, "Sign in to your PEROW account first.")                                                   \
    X(kNoSubscription, kOnPage, "There is no active subscription on this account.")                                             \
    X(kNoSubscriptionService, kOnPage, "Could not reach the subscription service.")                                             \
    X(kNoToken, kOnPage, "The service returned no valid token.")                                                                \
    X(kUsageLimit, kOnPage, "Usage limit reached. It resets at the time shown in the meter; on desktop you can switch to the free local AI.") \
    X(kCannotRam, kOnPage, "This computer cannot run the free local AI: needs about {1} GB free RAM, you have {2} GB.")         \
    X(kCannotDisk, kOnPage, "This computer cannot run the free local AI: needs about {1} GB free disk space.")                  \
    X(kOllamaNotRunningInstall, kOnPage, "Ollama is not running. Install it from ollama.com and start it.")                     \
    X(kModelMissing, kOnPage, "The local model is not downloaded yet. Press Download in AI settings.")                          \
    X(kSubInactive, kOnPage, "Subscription is not active. Open AI settings to subscribe or sign in.")                           \
    X(kNoKey, kOnPage, "No API key saved. Paste your Anthropic key in AI settings.")                                            \
    X(kAiOff, kOnPage, "AI is turned off. Choose a mode in AI settings.")                                                       \
    X(kOllamaDidNotStart, kOnPage, "Ollama did not start. Open it once by hand, then press Set up again.")                      \
    X(kUndoneMoved, kOnPage, "Undone: {1} was moved back.")                                                                     \
    X(kUndoneRemoved, kOnPage, "Undone: {1} was removed.")                                                                      \
    X(kUndoneRestored, kOnPage, "Undone: {1} was restored.")                                                                    \
    X(kUndoneFolder, kOnPage, "Undone: the folder {1} was removed.")                                                            \
    /* the download line */                                                                                                     \
    X(kStarting, kOnPage | kLabel, "Starting")                                                                                  \
    X(kStartingOllama, kOnPage | kLabel, "Starting Ollama")                                                                     \
    X(kDownloadingModel, kOnPage | kLabel, "Downloading the model")                                                             \
    X(kChecking, kOnPage | kLabel, "Checking the download")                                                                     \
    X(kFinishing, kOnPage | kLabel, "Finishing")                                                                                \
    /* model providers */                                                                                                       \
    X(kRejected, kOnPage, "Not signed in, or the key was rejected.")                                                            \
    X(kOauthRefused, kOnPage, "The OAuth token was refused or has expired. OAuth tokens are short-lived: paste a fresh one in AI settings, or use an API key.") \
    X(kRateLimited, kOnPage, "Rate limited. Try again in a minute.")                                                            \
    X(kRefused429, kOnPage, "Anthropic refused the request (429): {1}")                                                         \
    X(kNoNetwork, kOnPage, "Could not reach the AI service. Check your network connection.")                                    \
    X(kNoService, kOnPage, "Could not reach the AI service: {1}")                                                               \
    X(kServiceError, kOnPage, "AI service error {1}.")                                                                          \
    X(kServiceErrorWhy, kOnPage, "AI service error {1}: {2}")                                                                   \
    X(kNoCredit, kOnPage, "Your Anthropic account has no API credit. Max, Ultra and Team plans include monthly credit: if your plan qualifies, claim it on claude.ai in the Billing settings. Or buy credit at platform.claude.com/spending/billing.") \
    X(kUnreadable, kOnPage, "The answer of the AI could not be read.")                                                          \
    X(kOllamaNotRunning, kOnPage, "Ollama is not running.")                                                                     \
    X(kModelNotThere, kOnPage, "The model is not downloaded yet.")                                                              \
    X(kOllamaError, kOnPage, "Ollama error {1}.")                                                                               \
    X(kOllamaNotInstalled, kOnPage, "Ollama is not installed. Install it from ollama.com, then press Set up again.")            \
    X(kOllamaStartFailed, kOnPage, "Could not start Ollama.")                                                                   \
    X(kPullFailedWhy, kOnPage, "Ollama could not download the model: {1}")                                                      \
    X(kNoOllama, kOnPage, "Could not reach Ollama: {1}")                                                                        \
    X(kPullFailed, kOnPage, "The download failed.")                                                                             \
    /* network client and the task loop */                                                                                      \
    X(kOnlyHttp, kOnPage, "Only http and https links are allowed.")                                                             \
    X(kNoCurl, kOnPage, "The library libcurl is not installed.")                                                                \
    X(kNetworkStart, kOnPage, "The network could not be started.")                                                              \
    X(kStopped, kOnPage, "Stopped.")                                                                                            \
    X(kTooLarge, kOnPage, "The response was too large.")                                                                        \
    X(kNetworkError, kOnPage, "Network error.")                                                                                 \
    X(kTorWindows, kOnPage, "The AI cannot use the Tor proxy on Windows, so it does not connect.")                              \
    X(kBadAddress, kOnPage, "The address is not valid.")                                                                        \
    X(kTooManySteps, kOnPage, "Stopped after too many steps.")                                                                  \
    /* reasons why the free local AI is not offered */                                                                          \
    X(kNeedRam, kOnPage | kDrawn, "Needs about {1} GB free RAM, you have {2} GB.")                                              \
    X(kNeedDisk, kOnPage | kDrawn, "Needs about {1} GB free disk space.")                                                       \
    /* toasts */                                                                                                                \
    X(kDebugSent, kDrawn, "Debug log sent.")                                                                                    \
    X(kDebugNotSent, kDrawn, "Debug log could not be sent (server not reachable or sending too often).")                        \
    X(kDebugOn, kDrawn, "Debug logs are on.")                                                                                   \
    X(kDebugOff, kDrawn, "Debug logs are off.")                                                                                 \
    X(kDebugFirst, kDrawn, "Turn on debug logs first.")                                                                         \
    X(kOpenPageFirst, kDrawn, "Open a web page first, then press Research this page.")                                          \
    X(kSubSoon, kDrawn, "The subscription is coming soon.")                                                                     \
    X(kNoLocalAi, kDrawn, "Free local AI is not available on this computer: {1}")                                               \
    X(kNothingToUndo, kDrawn, "Nothing to undo: {1}")                                                                           \
    X(kNoChanges, kDrawn, "The list of changes is empty.")                                                                      \
    X(kCannotUndo, kDrawn, "The last change cannot be undone.")                                                                 \
    X(kWaitForAi, kDrawn, "Wait for the AI to finish first.")                                                                   \
    X(kNotAKey, kDrawn, "That does not look like an Anthropic API key or OAuth token (both start with sk-ant-).")               \
    X(kOauthSaved, kDrawn, "OAuth token saved.")                                                                                \
    X(kKeySaved, kDrawn, "Key saved.")                                                                                          \
    X(kKeyNotSaved, kDrawn, "Could not save the key.")                                                                          \
    X(kKeyRemoved, kDrawn, "Key removed.")                                                                                      \
    X(kAiFolder, kDrawn, "AI folder: {1}")                                                                                      \
    X(kExported, kDrawn, "Exported to {1}")                                                                                     \
    X(kExportFailed, kDrawn, "Export failed: {1}")                                                                              \
    X(kExportExists, kDrawn, "The export folder already exists.")                                                               \
    X(kExportNoFolder, kDrawn, "Could not create the export folder.")                                                           \
    X(kExportNoCopy, kDrawn, "Could not copy the files.")                                                                       \
    X(kCleared, kDrawn, "AI folder cleared.")                                                                                   \
    /* written by the script of perow://ai/ */                                                                                  \
    X(kStateOff, kOnPage | kLabel, "Off")                                                                                       \
    X(kStateLoading, kOnPage | kLabel, "Downloading")                                                                           \
    X(kStateReady, kOnPage | kLabel, "Ready")                                                                                   \
    X(kStateWorking, kOnPage | kLabel, "Working...")                                                                            \
    X(kStateError, kOnPage | kLabel, "Error")                                                                                   \
    X(kModeNone, kOnPage | kLabel, "No mode chosen")                                                                            \
    X(kModeLocal, kOnPage | kLabel, "Free: local AI")                                                                           \
    X(kModeSub, kOnPage | kLabel, "Subscription: Claude Sonnet")                                                                \
    X(kModeKey, kOnPage | kLabel, "Your Anthropic key")                                                                         \
    X(kFreeUnavailable, kOnPage, "Free option unavailable.")                                                                    \
    X(kFreeModel, kOnPage, "Free: {1} (about {2} GB download, needs about {3} GB of free RAM)")                                 \
    X(kKeyThere, kOnPage, "A key is saved (not shown).")                                                                        \
    X(kKeyNone, kOnPage, "No key saved.")                                                                                       \
    X(kKeyring, kOnPage, "Secrets are kept in the system keyring.")                                                             \
    X(kKeyFile, kOnPage, "Secrets are kept in an encrypted file in your PEROW data folder.")                                    \
    X(kRamFree, kOnPage | kLabel, "RAM free: {1} GB of {2} GB")                                                                 \
    X(kCores, kOnPage | kLabel, "{1} cores")                                                                                    \
    X(kOllamaRuns, kOnPage, "Ollama is running.")                                                                               \
    X(kOllamaIdle, kOnPage, "Ollama is installed but not running. Set up starts it.")                                           \
    X(kOllamaAbsent, kOnPage, "Ollama is not installed.")                                                                       \
    X(kHaveModel, kOnPage, "The model is downloaded.")                                                                          \
    X(kQuota5h, kOnPage, "5-hour: {1} of {2} (resets {3})")                                                                     \
    X(kQuotaWeek, kOnPage, "This week: {1} of {2} (resets {3})")                                                                \
    X(kQuotaMonth, kOnPage, "This month: {1} of {2}")                                                                           \
    X(kWrote, kOnPage, "Wrote {1}")                                                                                             \
    X(kPromptResearch, kOnPage, "Research this page: summarise it, list its key claims with source links, and save the result as a Markdown file in research/.") \
    X(kPromptNote, kOnPage, "Save a note about:")                                                                               \
    X(kPromptOrganise, kOnPage, "Look at my sandbox folders and propose how to organise them. List the moves first, do not move anything yet.") \
    X(kPromptDoc, kOnPage, "Write a new Markdown document in docs/ about:")

namespace horeyeus::ai::text {

inline constexpr unsigned kOnPage = 1, kDrawn = 2, kLabel = 4;

#define PEROW_AI_TEXT_NAME(name, where, value) inline constexpr char name[] = value;
PEROW_AI_TEXTS(PEROW_AI_TEXT_NAME)
#undef PEROW_AI_TEXT_NAME

struct Listed {
    const char* name;
    const char* text;
    unsigned where;
};
inline const std::vector<Listed>& all() {
#define PEROW_AI_TEXT_ROW(name, where, value) {#name, name, where},
    static const std::vector<Listed> list = {PEROW_AI_TEXTS(PEROW_AI_TEXT_ROW)};
#undef PEROW_AI_TEXT_ROW
    return list;
}

// True for a text of the list without values, which therefore needs no frame around it.
inline bool is_own(const std::string& s) {
    for (const Listed& t : all())
        if (s == t.text) return true;
    return false;
}

// The text with its values in place of {1}, {2}, {3}. A value is put in as it is and not read again.
inline std::string fill(const char* text, std::initializer_list<std::string> values) {
    std::string out;
    for (const char* p = text; *p; ++p) {
        if (p[0] == '{' && p[1] >= '1' && p[1] <= '9' && p[2] == '}' && static_cast<std::size_t>(p[1] - '1') < values.size()) {
            out += *(values.begin() + (p[1] - '1'));
            p += 2;
        } else {
            out += *p;
        }
    }
    return out;
}

// Words of an engine or a server, kept short enough for the page to translate the sentence around them (UTF-8 whole).
inline std::string clip(std::string s) {
    constexpr std::size_t kMax = 200;
    if (s.size() <= kMax) return s;
    std::size_t n = kMax;
    while (n > 0 && (static_cast<unsigned char>(s[n]) & 0xC0) == 0x80) --n;
    s.resize(n);
    return s + "...";
}

// pick_tier() (ai_core.hpp) gives its reason as the end of a sentence, "needs about ...": on its own, and behind the
// words that name what it refuses.
inline std::string reason_sentence(std::string why) {
    if (why.empty()) return why;
    why[0] = static_cast<char>(std::toupper(static_cast<unsigned char>(why[0])));
    return why + ".";
}
inline std::string cannot_run(const std::string& why) { return "This computer cannot run the free local AI: " + why + "."; }

// What Ollama says while it pulls a model, as one of our own words; an unknown word counts as downloading.
inline const char* pull_status(const std::string& said) {
    if (said == "pulling manifest") return kStarting;
    if (said.rfind("verifying", 0) == 0) return kChecking;
    if (said == "writing manifest" || said.rfind("removing", 0) == 0 || said == "success") return kFinishing;
    return kDownloadingModel;
}

}  // namespace horeyeus::ai::text

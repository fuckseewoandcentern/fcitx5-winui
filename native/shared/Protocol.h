#pragma once

#include <Windows.h>
#include <cstdint>

namespace WeaselFluent
{
inline constexpr std::uint32_t kMagic = 0x55465757;
inline constexpr std::uint16_t kMajor = 1;
inline constexpr std::uint16_t kMinor = 0;
inline constexpr std::uint32_t kMaxTextChars = 128;
inline constexpr DWORD kPipeTimeoutMs = 250;

inline constexpr GUID kTipClsid =
{ 0x8F3C1A72, 0x6B4E, 0x4D91, { 0x9C, 0x2A, 0x1E, 0x7B, 0x5D, 0x0A, 0x4F, 0x18 } };
inline constexpr GUID kProfileGuid =
{ 0x2A9D6E41, 0x7C08, 0x4B55, { 0x8F, 0x13, 0x6D, 0x4E, 0x9A, 0x1C, 0x7B, 0x20 } };
inline constexpr LANGID kLangId = 0x0804;

enum class Command : std::uint32_t
{
    Ping = 1,
    KeyEvent = 2,
    FocusChanged = 3,
    Activate = 4,
    Deactivate = 5,
    SelectCandidate = 6,
    QueryState = 7,
    SetAsciiMode = 8,
    CommitText = 9,
    EndSession = 10,
    SetUiIntegrated = 11,
};

enum class EditAction : std::uint32_t
{
    None = 0,
    Rewrite = 1,
    Commit = 2,
    Cancel = 3,
};

enum RequestFlags : std::uint32_t
{
    RequestFlagNone = 0,
    RequestFlagKeyDown = 1u << 0,
    RequestFlagFocused = 1u << 1,
    RequestFlagAnchorValid = 1u << 2,
    RequestFlagIntegratedUi = 1u << 3,
    RequestFlagPreview = 1u << 4,
};

enum ResponseFlags : std::uint32_t
{
    ResponseFlagNone = 0,
    ResponseFlagHandled = 1u << 0,
    ResponseFlagComposing = 1u << 1,
    ResponseFlagAsciiMode = 1u << 2,
    ResponseFlagTextValid = 1u << 3,
};

#pragma pack(push, 1)
struct MessageHeader
{
    std::uint32_t magic;
    std::uint16_t major;
    std::uint16_t minor;
    std::uint16_t headerSize;
    std::uint16_t reserved;
    std::uint32_t totalSize;
    std::uint32_t command;
    std::uint32_t flags;
    std::uint64_t requestId;
};

struct KeyRequest
{
    MessageHeader header;
    std::uint32_t structSize;
    std::uint32_t virtualKey;
    std::uint32_t flags;
    RECT anchor;
    std::uint64_t sessionId;
    std::uint32_t candidateIndex;
    std::uint32_t textLength;
    WCHAR text[kMaxTextChars];
};

struct KeyResponse
{
    MessageHeader header;
    std::uint32_t structSize;
    std::int32_t operationResult;
    std::uint32_t action;
    std::uint32_t flags;
    std::uint32_t highlightedIndex;
    std::uint32_t candidateCount;
    std::uint32_t textLength;
    WCHAR text[kMaxTextChars];
    WCHAR preedit[kMaxTextChars];
    WCHAR candidates[kMaxTextChars];
};
#pragma pack(pop)

static_assert(sizeof(MessageHeader) == 32);

inline void InitHeader(MessageHeader& header, Command command, std::uint32_t totalSize, std::uint64_t requestId)
{
    header = {};
    header.magic = kMagic;
    header.major = kMajor;
    header.minor = kMinor;
    header.headerSize = sizeof(MessageHeader);
    header.totalSize = totalSize;
    header.command = static_cast<std::uint32_t>(command);
    header.requestId = requestId;
}

inline bool IsValidHeader(const MessageHeader& header)
{
    return header.magic == kMagic &&
        header.major == kMajor &&
        header.headerSize >= sizeof(MessageHeader) &&
        header.totalSize >= header.headerSize;
}

void BuildPipeName(wchar_t (&name)[128]);
}

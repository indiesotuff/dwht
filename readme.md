# DWHT - Discord WebHook Tool

A single-header C++ library for sending fancy Discord webhook messages from Windows programs. Embeds, image and file uploads, screenshots, async sending, message editing, threads and markdown helpers, all with a short chainable API.

```cpp
#include "dwht.hpp"

DWHT hook("https://discord.com/api/webhooks/ID/TOKEN");

hook.MsgStart("Macro finished " + DWHT::Bold("fast"));
hook.NewEmbed("Run Complete", DWHT::Green, "All 50 loops done")
    .AddField("Time", "3m 12s", true)
    .AddField("Loops", "50", true)
    .SetFooter("v1.0")
    .SetTimestamp()
    .SetImageFile("C:/pics/result.png");
hook.MsgEnd();
```

## Contents

- [Features](#features)
- [Requirements](#requirements)
- [Installation](#installation)
- [Building](#building)
- [Getting a webhook URL](#getting-a-webhook-url)
- [How it works](#how-it-works)
- [API reference](#api-reference)
- [Examples](#examples)
- [Limits](#limits)
- [Thread safety](#thread-safety)
- [Troubleshooting](#troubleshooting)
- [FAQ](#faq)

## Features

- **Single header.** Copy `dwht.hpp` into your project and include it.
- **No dependencies.** Uses WinHTTP, which ships with Windows.
- **Embeds** with title, description, color, author, thumbnail, image, footer, timestamp and fields.
- **Image and file uploads**, including images shown inside an embed.
- **Screenshots** of the whole desktop (opt-in, uses GDI+).
- **Async sending** on a background thread so your UI never freezes.
- **Edit and delete** messages after sending them.
- **Threads and forum posts.**
- **Markdown helpers** for bold, code blocks, mentions, Discord timestamps and more.
- **Automatic rate-limit handling.** Waits and retries when Discord answers 429.
- **Limits enforced for you.** Over-long text is trimmed instead of failing the send.

## Requirements

- Windows
- A C++11 (or newer) compiler: MSVC, or MinGW-w64 / MSYS2 g++
- Nothing else

DWHT does not work on Linux or macOS because it uses WinHTTP. Including it there gives a clear compile error.

## Installation

Copy `dwht.hpp` next to your source files and include it:

```cpp
#include "dwht.hpp"
```

## Building

**MinGW / MSYS2 (g++)** needs the libraries passed on the command line, because `#pragma comment(lib, ...)` is ignored by g++:

```
g++ main.cpp -o main.exe -lwinhttp
```

If you use screenshots (`#define DWHT_SCREENSHOT`), also link GDI+ and OLE:

```
g++ main.cpp -o main.exe -lwinhttp -lgdiplus -lole32
```

Add `-static` if you want an exe that runs without the MinGW runtime DLLs next to it.

**MSVC / Visual Studio** needs nothing extra. The header links `winhttp.lib` (and `gdiplus.lib` with screenshots) automatically.

**CMake:**

```cmake
target_link_libraries(my_app PRIVATE winhttp)
# with screenshots:
# target_link_libraries(my_app PRIVATE winhttp gdiplus ole32)
```

## Getting a webhook URL

1. In Discord, open the channel's settings.
2. Go to **Integrations**, then **Webhooks**, then **New Webhook**.
3. Click **Copy Webhook URL**.

The URL looks like `https://discord.com/api/webhooks/ID/TOKEN`.

> **Treat the URL like a password.** Anyone who has it can post to your channel. Do not hardcode it in code you push to GitHub. Read it from an environment variable or a config file that is in your `.gitignore`. If it ever leaks, delete the webhook in Discord and create a new one.

## How it works

You build a message, then send it:

1. `MsgStart()` begins a fresh message and clears the previous one.
2. Add content, embeds and files.
3. `MsgEnd()` sends it (and blocks until Discord answers), or `MsgEndAsync()` sends it on a background thread.

After sending, the message is cleared automatically. Your username, avatar and thread destination stay set, so you only configure them once.

`NewEmbed()` starts a new embed. The `Set*` and `Add*` embed functions apply to the most recent embed, so you chain them directly after `NewEmbed()`. Calling one before any `NewEmbed()` creates an empty embed for you.

Every builder function returns `DWHT&`, so calls can be chained, or written as separate statements. Both styles work.

## API reference

### Constructor and settings

| Function | Description |
|---|---|
| `DWHT(url = "")` | Creates a webhook sender for the given URL. |
| `SetWebhookUrl(url)` | Changes the webhook URL later. |
| `SetAutoRetry(bool)` | Turns automatic rate-limit retry on or off. On by default. When Discord answers 429, DWHT waits the time Discord asks (up to 10 s) and tries again, up to 3 retries. |

### Message

| Function | Description |
|---|---|
| `MsgStart(content = "")` | Starts a new message, clearing any unsent content, embeds and files. The optional text is the plain message above the embeds. |
| `SetContent(text)` | Sets or replaces the plain message text. |
| `SetUsername(name)` | Overrides the webhook's display name. Persists between messages. |
| `SetAvatarUrl(url)` | Overrides the webhook's avatar with an image URL. Persists between messages. |
| `TTS(on = true)` | Sends as a text-to-speech message. |
| `Silent()` | Sends without a notification ping. |
| `SuppressEmbeds()` | Hides link previews in the message. |
| `NoMentions()` | Stops `@everyone`, `@role` and `@user` in the text from pinging anyone. |
| `Thread(threadId)` | Posts into an existing thread. Persists between messages. |
| `ThreadName(name)` | In a forum channel, creates a new post with this title. |

### Embeds

All of these apply to the most recent embed.

| Function | Description |
|---|---|
| `NewEmbed(title = "", color = Blurple, text = "")` | Starts a new embed. `color` is `0xRRGGBB` or a `DWHT::` color name. `text` is the embed description. |
| `SetTitleUrl(url)` | Makes the title a clickable link. |
| `SetAuthor(name, url = "", iconUrl = "")` | Adds the small author line above the title. |
| `SetThumbnail(url)` | Small image in the top right, from a URL. |
| `SetImage(url)` | Large image below the text, from a URL. |
| `SetFooter(text, iconUrl = "")` | Footer text with an optional icon. |
| `SetTimestamp()` | Adds the current time next to the footer. |
| `SetTimestamp(unixSeconds)` | Adds a specific time. |
| `AddField(name, value, inlineField = false)` | Adds a field. Inline fields sit side by side, up to three per row. |
| `AddBlankField(inlineField = false)` | Adds an invisible spacer field. |

### Embed images from your computer

| Function | Description |
|---|---|
| `SetImageFile(path)` | Uploads a local image and shows it as the embed's large image. |
| `SetThumbnailFile(path)` | Uploads a local image and shows it as the embed's thumbnail. |
| `SetImageBytes(name, data)` | Same as `SetImageFile`, but from memory. `name` needs an extension, like `"pic.png"`. |
| `SetImageScreenshot(name = "screenshot.png")` | Takes a screenshot and shows it in the embed. Needs `DWHT_SCREENSHOT`. |

### File attachments

| Function | Description |
|---|---|
| `AttachFile(path, description = "", spoiler = false)` | Attaches a file from disk. Images get a preview in Discord. `description` is the alt text. `spoiler = true` blurs it until clicked. |
| `AttachBytes(name, data, description = "", spoiler = false)` | Attaches data from memory under the given file name. |
| `AttachText(name, text, spoiler = false)` | Attaches a string as a text file. Handy for logs. |
| `AttachScreenshot(name = "screenshot.png", spoiler = false)` | Attaches a PNG screenshot of all monitors. Needs `DWHT_SCREENSHOT`. |

File names are cleaned up for you (unsafe characters become `_`, duplicates get a number prefix). Files that cannot be read set `LastError()`.

### Sending

| Function | Description |
|---|---|
| `MsgEnd()` | Sends the message and waits for Discord's answer. Returns `true` on success. |
| `MsgEndAsync(callback = nullptr)` | Sends on a background thread and returns immediately. The optional callback receives a `DWHT::Result` and runs on that thread. |
| `MsgEdit(messageId)` | Replaces a message you sent earlier with the one you just built. |
| `MsgDelete(messageId)` | Deletes a message this webhook sent. |
| `Say(text)` | Shortcut for `MsgStart(text)` followed by `MsgEnd()`. |

### Results and errors

After `MsgEnd()`, `MsgEdit()`, `MsgDelete()` or `Say()`:

| Function | Description |
|---|---|
| `LastOk()` | `true` if the last call succeeded. |
| `LastStatus()` | HTTP status code. `200` means sent. `0` means the request never reached Discord. |
| `LastError()` | Description of what went wrong, empty on success. |
| `LastResponse()` | Raw response from Discord. |
| `LastMessageId()` | Id of the last message sent successfully. Use it with `MsgEdit` and `MsgDelete`. |

`MsgEndAsync` hands you a `DWHT::Result` instead:

```cpp
struct Result {
    bool ok;               // true on success
    int status;            // HTTP status code
    std::string response;  // raw response from Discord
    std::string error;     // error description, empty on success
    std::string messageId; // id of the sent message
};
```

### Debugging

| Function | Description |
|---|---|
| `BuildJson()` | Returns the JSON payload for the message you have built so far, without sending. |

### Colors

```cpp
DWHT::Red     DWHT::Green   DWHT::Blue    DWHT::Blurple
DWHT::Yellow  DWHT::Gold    DWHT::Orange  DWHT::Purple
DWHT::Pink    DWHT::Cyan    DWHT::Gray    DWHT::White   DWHT::Black
```

| Function | Description |
|---|---|
| `DWHT::Rgb(r, g, b)` | Makes a color from 0-255 red, green and blue values. Plain `0xRRGGBB` numbers work too. |

### Markdown helpers

Static functions that wrap text in Discord formatting. Use them in message text, embed text and field values.

| Function | Result |
|---|---|
| `Bold(s)` | `**s**` |
| `Italic(s)` | `*s*` |
| `Underline(s)` | `__s__` |
| `Strike(s)` | `~~s~~` |
| `Code(s)` | `` `s` `` |
| `CodeBlock(s, lang = "")` | A fenced code block, optionally with syntax highlighting. |
| `Spoiler(s)` | `\|\|s\|\|` |
| `Quote(s)` | `> s` |
| `Link(text, url)` | `[text](url)` |
| `Mention(userId)` | `<@userId>` |
| `MentionRole(roleId)` | `<@&roleId>` |
| `MentionChannel(channelId)` | `<#channelId>` |
| `Emoji(name, id)` | `<:name:id>` for custom server emoji. |
| `Timestamp(unixSeconds, style = 'R')` | A time Discord shows in each viewer's own time zone. Styles: `t` short time, `T` long time, `d` short date, `D` long date, `f` short date and time, `F` long date and time, `R` relative ("5 minutes ago"). |
| `Now()` | Current time as a long-time Discord timestamp. |

## Examples

### Plain message

```cpp
DWHT hook(url);
hook.Say("Hello world!");
```

### Basic embed

```cpp
hook.MsgStart();
hook.NewEmbed("Run Complete", DWHT::Green, "Everything went fine.");
hook.MsgEnd();
```

### Fully loaded embed

```cpp
hook.MsgStart("New report " + DWHT::Mention("123456789012345678"));
hook.NewEmbed("Daily Report", 0x00FF88, "Here is today's summary.")
    .SetTitleUrl("https://example.com/report")
    .SetAuthor("Report Bot", "https://example.com", "https://example.com/icon.png")
    .SetThumbnail("https://example.com/thumb.png")
    .AddField("Users", "1,204", true)
    .AddField("Errors", "3", true)
    .AddBlankField(true)
    .AddField("Notes", "All systems normal")
    .SetFooter("Generated by DWHT", "https://example.com/icon.png")
    .SetTimestamp();
hook.MsgEnd();
```

### Multiple embeds in one message

```cpp
hook.MsgStart();
hook.NewEmbed("Embed one", DWHT::Blue, "First");
hook.NewEmbed("Embed two", DWHT::Orange, "Second");
hook.NewEmbed("Embed three", DWHT::Red, "Third");
hook.MsgEnd();
```

### Image from disk inside an embed

```cpp
hook.MsgStart();
hook.NewEmbed("Result", DWHT::Purple, "Here is the picture")
    .SetImageFile("C:/pics/result.png")
    .SetThumbnailFile("C:/pics/logo.png");
hook.MsgEnd();
```

### Attach files

```cpp
hook.MsgStart("Logs attached");
hook.AttachFile("C:/logs/run.log", "Run log");
hook.AttachFile("C:/pics/secret.png", "", true);     // spoiler
hook.AttachText("notes.txt", "some text\nmore text");
hook.MsgEnd();
```

### Screenshot

Enable it before the include:

```cpp
#define DWHT_SCREENSHOT
#include "dwht.hpp"

hook.MsgStart("Current screen:");
hook.AttachScreenshot();
hook.MsgEnd();

// or inside an embed
hook.MsgStart();
hook.NewEmbed("Screen", DWHT::Blue, "Captured just now").SetImageScreenshot();
hook.MsgEnd();
```

Build with `-lwinhttp -lgdiplus -lole32` on g++. The screenshot captures all monitors. Exclusive-fullscreen games may show up black or empty, while windowed and borderless games work.

### Async sending (keeps your UI smooth)

Use this in programs that keep running, like a GUI or overlay:

```cpp
hook.MsgStart();
hook.NewEmbed("Started", DWHT::Green, "Macro is running");
hook.MsgEndAsync();                      // returns immediately

// with a callback
hook.MsgStart("Hello");
hook.MsgEndAsync([](const DWHT::Result& r) {
    if (!r.ok) std::printf("Failed: %s\n", r.error.c_str());
});
```

If your program exits right after `MsgEndAsync()`, the background thread is killed before it finishes and nothing is sent. In short programs, use `MsgEnd()` instead, or wait for the callback.

### Checking for errors

```cpp
if (!hook.MsgEnd()) {
    std::printf("HTTP %d: %s\n", hook.LastStatus(), hook.LastError().c_str());
}
```

### Edit and delete messages

```cpp
hook.MsgStart();
hook.NewEmbed("Status", DWHT::Yellow, "Running...");
hook.MsgEnd();
std::string id = hook.LastMessageId();

// later: replace it with a new message
hook.MsgStart();
hook.NewEmbed("Status", DWHT::Green, "Finished!");
hook.MsgEdit(id);

// or delete it
hook.MsgDelete(id);
```

### Custom name and avatar

```cpp
hook.SetUsername("Macro Bot");
hook.SetAvatarUrl("https://example.com/avatar.png");
hook.Say("This comes from Macro Bot");
```

### Threads and forum channels

```cpp
hook.Thread("123456789012345678");        // post into an existing thread
hook.Say("Posted in the thread");

// forum channel: create a new post
DWHT forum(forumWebhookUrl);
forum.MsgStart("First message of the post");
forum.ThreadName("Bug report");
forum.MsgEnd();
```

### Silent messages and no pings

```cpp
hook.MsgStart("@everyone maintenance in 5 minutes");
hook.NoMentions();    // text shows, nobody gets pinged
hook.Silent();        // no notification sound
hook.MsgEnd();
```

### Markdown helpers

```cpp
hook.MsgStart(
    DWHT::Bold("Build ") + DWHT::Code("v1.2.3") + " finished " +
    DWHT::Timestamp(time(nullptr), 'R') + "\n" +
    DWHT::Link("View logs", "https://example.com/logs") + "\n" +
    DWHT::CodeBlock("int main() { return 0; }", "cpp"));
hook.MsgEnd();
```

### Keeping your webhook URL out of your code

```cpp
const char* url = std::getenv("DWHT_WEBHOOK_URL");
if (!url) { std::printf("Set DWHT_WEBHOOK_URL\n"); return 1; }
DWHT hook(url);
```

Then run in a terminal:

```
set DWHT_WEBHOOK_URL=https://discord.com/api/webhooks/ID/TOKEN
main.exe
```

A complete runnable program is in [`example.cpp`](example.cpp).

## Limits

DWHT trims text to Discord's limits for you, so over-long values are cut instead of making the whole send fail.

| Item | Limit |
|---|---|
| Message text | 2000 characters |
| Username | 80 characters |
| Embeds per message | 10 |
| Embed title | 256 characters |
| Embed description | 4096 characters |
| Fields per embed | 25 |
| Field name | 256 characters |
| Field value | 1024 characters |
| Footer text | 2048 characters |
| Author name | 256 characters |
| Files per message | 10 |
| File size | 25 MB in DWHT (Discord's own limit may be lower for your server) |

Discord also limits the combined text of all embeds in one message to 6000 characters. DWHT does not check that one, so Discord answers with an error you can read in `LastError()`.

Webhooks are also rate limited by Discord. With auto-retry on, DWHT waits and retries for you.

## Thread safety

A `DWHT` object is not safe to use from several threads at the same time. Build and send each message from one thread at a time, or use a separate `DWHT` object per thread.

`MsgEndAsync()` copies the finished message before it returns, so you can reuse the same object right away to build the next message, even while the previous one is still being sent.

## Troubleshooting

**Linker errors like `undefined reference to __imp_WinHttpOpen`**
You did not link WinHTTP. With g++ add `-lwinhttp` to the command. With screenshots, also add `-lgdiplus -lole32`.

**`fatal error: dwht.hpp: No such file or directory`**
The header must be in the same folder as your source file, or in a folder you pass with `-I`.

**Nothing shows up in Discord and the program exits instantly**
If you used `MsgEndAsync()` in a short program, the program ended before the send finished. Use `MsgEnd()`, or wait for the callback.

**`LastStatus()` is 401 or 404**
The webhook URL is wrong or the webhook was deleted. Copy the URL again from Discord.

**`LastStatus()` is 400**
Discord rejected the content. Read `LastError()` for the reason. Common causes are an embed with no text at all, an invalid image URL, or all embeds together exceeding 6000 characters.

**`LastStatus()` is 413**
The upload is too large for your server's file size limit.

**`LastStatus()` is 0**
The request never reached Discord. Check `LastError()` and your internet connection.

**Image in the embed does not appear**
The embed needs a valid image. With `SetImageFile` make sure the path exists and the file is a real image (png, jpg, gif or webp). With `SetImage` the URL must be public and point directly at the image.

**Screenshot functions do not exist**
Add `#define DWHT_SCREENSHOT` before `#include "dwht.hpp"`.

**Screenshot is black**
Exclusive-fullscreen games cannot be captured this way. Switch the game to windowed or borderless.

## FAQ

**Does it support bots, slash commands or reading messages?**
No. DWHT only sends through webhooks. Webhooks cannot read messages or respond to users.

**Can I use it with Visual Studio?**
Yes. Just include the header. No extra project settings are needed.

**Why is `MsgEnd()` slow?**
It waits for Discord's reply, which takes a moment, and longer with big uploads. Use `MsgEndAsync()` if that matters, for example in a render loop.

**Can I send the same message twice?**
No. The message is cleared after sending. Build it again, or put the building code in a function and call it twice.
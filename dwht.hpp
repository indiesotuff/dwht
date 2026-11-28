// ============================================================================
//  DWHT - Discord WebHook Tool                          v2.0.0
//  Single-header Discord webhook sender for C++ (Windows). No dependencies.
//
//  Embeds, image / file uploads, screenshots, async sending, edit & delete,
//  threads, markdown helpers, automatic rate-limit retry.
//
//  Requirements : Windows, C++11 or newer, WinHTTP (ships with Windows)
//  Build (MinGW): g++ main.cpp -o main.exe -lwinhttp
//                 add  -lgdiplus -lole32  if you #define DWHT_SCREENSHOT
//  Build (MSVC) : nothing to do, the pragmas below link everything for you
//
//  Optional     : #define DWHT_SCREENSHOT before including to enable screenshots
//
//  Quick start:
//      #include "dwht.hpp"
//      DWHT hook("https://discord.com/api/webhooks/ID/TOKEN");
//      hook.MsgStart();
//      hook.NewEmbed("Hello", DWHT::Green, "It works!");
//      hook.MsgEnd();
//
//  Full documentation and examples: see README.md
//  Treat your webhook URL like a password. Never commit it to a public repo.
// ============================================================================
#pragma once

#ifndef _WIN32
  #error "DWHT is Windows-only (it uses WinHTTP)."
#endif

#define DWHT_VERSION "2.0.0"


#include <windows.h>
#include <winhttp.h>
#include <string>
#include <vector>
#include <functional>
#include <thread>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <cwchar>
#include <cctype>

#ifdef DWHT_SCREENSHOT
  #include <objidl.h>
  #ifdef NOMINMAX
    using std::min;
    using std::max;
  #endif
  #include <gdiplus.h>
  #pragma comment(lib, "gdiplus.lib")
#endif
#pragma comment(lib, "winhttp.lib")

class DWHT {
public:
    // ------------------------------------------------------------ colors
    enum Color : int {
        Red = 0xED4245, Green = 0x57F287, Blue = 0x3498DB, Blurple = 0x5865F2,
        Yellow = 0xFEE75C, Gold = 0xF1C40F, Orange = 0xE67E22, Purple = 0x9B59B6,
        Pink = 0xEB459E, Cyan = 0x1ABC9C, Gray = 0x95A5A6, White = 0xFFFFFF, Black = 0x000000
    };
    static int Rgb(int r, int g, int b) { return ((r & 255) << 16) | ((g & 255) << 8) | (b & 255); }

    // What you get back from async sends (and what the Last*() getters mirror).
    struct Result {
        bool ok = false;
        int status = 0;
        std::string response, error, messageId;
    };

private:
    struct Field { std::string name, value; bool inl = false; };
    struct Embed {
        std::string title, text, url, authorName, authorUrl, authorIcon;
        std::string thumb, image, footer, footerIcon, timestamp;
        int color = Blurple;
        std::vector<Field> fields;
    };
    struct Attachment { std::string name, mime, desc, data; };
    struct Request { std::string method, url, contentType, body; };

    // tiny JSON object builder
    struct JObj {
        std::string s = "{";
        bool first = true;
        void Key(const char* k) { if (!first) s += ","; first = false; s += "\""; s += k; s += "\":"; }
        JObj& Str(const char* k, const std::string& v) { Key(k); s += DWHT::Q(v); return *this; }
        JObj& Raw(const char* k, const std::string& v) { Key(k); s += v; return *this; }
        JObj& Int(const char* k, long long v)          { Key(k); s += std::to_string(v); return *this; }
        JObj& Bool(const char* k, bool v)              { Key(k); s += v ? "true" : "false"; return *this; }
        std::string End() const { return s + "}"; }
    };

public:
    explicit DWHT(const std::string& webhookUrl = "") : m_url(webhookUrl) {}

    void SetWebhookUrl(const std::string& url) { m_url = url; }
    void SetAutoRetry(bool on) { m_autoRetry = on; }   // auto-wait & retry on Discord rate limits (default on)

    // ============================================================ MESSAGE
    // Starts a fresh message. Clears content/embeds/files/flags.
    // Username, avatar and thread destination persist between messages.
    DWHT& MsgStart(const std::string& content = "") {
        ResetMessage();
        m_content = content;
        return *this;
    }
    DWHT& SetContent(const std::string& text)   { m_content = text; return *this; }
    DWHT& SetUsername(const std::string& name)  { m_username = name; return *this; }
    DWHT& SetAvatarUrl(const std::string& url)  { m_avatar = url; return *this; }
    DWHT& TTS(bool on = true)                   { m_tts = on; return *this; }
    DWHT& Silent()                              { m_flags |= 4096; return *this; }   // no notification ping
    DWHT& SuppressEmbeds()                      { m_flags |= 4; return *this; }      // hide link previews
    DWHT& NoMentions()                          { m_noMentions = true; return *this; } // @everyone/@user won't ping
    DWHT& Thread(const std::string& threadId)   { m_threadId = threadId; return *this; } // post into existing thread
    DWHT& ThreadName(const std::string& name)   { m_threadName = name; return *this; }  // forum channel: new post title

    // ============================================================ EMBEDS
    // Adds a new embed. color: 0xRRGGBB or DWHT::Red etc. Chain the Set*/Add* calls below onto it.
    DWHT& NewEmbed(const std::string& title = "", int color = Blurple, const std::string& text = "") {
        Embed e; e.title = title; e.color = color; e.text = text;
        m_embeds.push_back(e);
        return *this;
    }
    // These all apply to the most recent embed.
    DWHT& SetTitleUrl(const std::string& url)   { E().url = url; return *this; }
    DWHT& SetAuthor(const std::string& name, const std::string& url = "", const std::string& iconUrl = "") {
        Embed& e = E(); e.authorName = name; e.authorUrl = url; e.authorIcon = iconUrl; return *this;
    }
    DWHT& SetThumbnail(const std::string& url)  { E().thumb = url; return *this; }
    DWHT& SetImage(const std::string& url)      { E().image = url; return *this; }
    DWHT& SetFooter(const std::string& text, const std::string& iconUrl = "") {
        Embed& e = E(); e.footer = text; e.footerIcon = iconUrl; return *this;
    }
    DWHT& SetTimestamp()                        { E().timestamp = Iso8601(time(nullptr)); return *this; }
    DWHT& SetTimestamp(time_t unixSeconds)      { E().timestamp = Iso8601(unixSeconds); return *this; }
    DWHT& AddField(const std::string& name, const std::string& value, bool inlineField = false) {
        Field f; f.name = name; f.value = value; f.inl = inlineField;
        E().fields.push_back(f);
        return *this;
    }
    DWHT& AddBlankField(bool inlineField = false) {   // invisible spacer
        return AddField("\xE2\x80\x8B", "\xE2\x80\x8B", inlineField);
    }

    // Upload a local image and show it INSIDE the embed (big image / small thumbnail).
    DWHT& SetImageFile(const std::string& path) {
        std::string data;
        if (!LoadFileBytes(path, data)) return *this;
        std::string n = AddAttachment(BaseName(path), data, "", "", false);
        if (!n.empty()) E().image = "attachment://" + n;
        return *this;
    }
    DWHT& SetThumbnailFile(const std::string& path) {
        std::string data;
        if (!LoadFileBytes(path, data)) return *this;
        std::string n = AddAttachment(BaseName(path), data, "", "", false);
        if (!n.empty()) E().thumb = "attachment://" + n;
        return *this;
    }
    // Same but from memory (e.g. an image you encoded yourself). name must have an extension: "pic.png"
    DWHT& SetImageBytes(const std::string& name, const std::string& data) {
        std::string n = AddAttachment(name, data, "", "", false);
        if (!n.empty()) E().image = "attachment://" + n;
        return *this;
    }

    // ============================================================ FILES
    // Attach any file to the message (images show as previews automatically).
    DWHT& AttachFile(const std::string& path, const std::string& description = "", bool spoiler = false) {
        std::string data;
        if (LoadFileBytes(path, data)) AddAttachment(BaseName(path), data, "", description, spoiler);
        return *this;
    }
    DWHT& AttachBytes(const std::string& name, const std::string& data, const std::string& description = "", bool spoiler = false) {
        AddAttachment(name, data, "", description, spoiler);
        return *this;
    }
    // Great for logs: AttachText("log.txt", myString)
    DWHT& AttachText(const std::string& name, const std::string& text, bool spoiler = false) {
        AddAttachment(name, text, "text/plain", "", spoiler);
        return *this;
    }

#ifdef DWHT_SCREENSHOT
    // Grabs the whole desktop (all monitors) as a PNG and attaches it.
    DWHT& AttachScreenshot(const std::string& name = "screenshot.png", bool spoiler = false) {
        std::string png;
        if (CaptureScreenPng(png)) AddAttachment(name, png, "image/png", "", spoiler);
        else m_last.error = "Screenshot failed";
        return *this;
    }
    // Screenshot shown inside the current embed.
    DWHT& SetImageScreenshot(const std::string& name = "screenshot.png") {
        std::string png;
        if (CaptureScreenPng(png)) {
            std::string n = AddAttachment(name, png, "image/png", "", false);
            if (!n.empty()) E().image = "attachment://" + n;
        } else m_last.error = "Screenshot failed";
        return *this;
    }
#endif

    // ============================================================ SENDING
    // Sends the message and BLOCKS until Discord answers. Returns true on success.
    bool MsgEnd()                         { return Run("POST", ""); }
    // Edits a message you sent before (use LastMessageId() or Result::messageId).
    bool MsgEdit(const std::string& messageId) { return Run("PATCH", messageId); }
    // Deletes a message sent by this webhook.
    bool MsgDelete(const std::string& messageId) {
        Request rq; rq.method = "DELETE";
        rq.url = m_url + "/messages/" + messageId + (m_threadId.empty() ? "" : "?thread_id=" + m_threadId);
        Result r = Http(rq, m_autoRetry);
        Store(r);
        return r.ok;
    }
    // Sends on a background thread so your UI/render loop never stalls.
    // The optional callback runs on that thread when finished.
    void MsgEndAsync(std::function<void(const Result&)> done = nullptr) {
        if (!HasPayload()) {
            Result r; r.error = "Nothing to send";
            if (done) done(r);
            return;
        }
        Request rq = Build("POST", "");
        bool retry = m_autoRetry;
        ResetMessage();
        std::thread([rq, retry, done]() {
            Result r = Http(rq, retry);
            if (done) done(r);
        }).detach();
    }
    // One-liner: plain text message.
    bool Say(const std::string& text) { MsgStart(text); return MsgEnd(); }

    // Result of the last blocking send/edit/delete.
    bool               LastOk() const        { return m_last.ok; }
    int                LastStatus() const    { return m_last.status; }      // HTTP code (200 = sent)
    const std::string& LastError() const     { return m_last.error; }
    const std::string& LastResponse() const  { return m_last.response; }
    const std::string& LastMessageId() const { return m_lastMessageId; }

    // The JSON payload for the current message (debugging).
    std::string BuildJson() const {
        JObj o;
        if (!m_content.empty())    o.Str("content", Trunc(m_content, 2000));
        if (!m_username.empty())   o.Str("username", Trunc(m_username, 80));
        if (!m_avatar.empty())     o.Str("avatar_url", m_avatar);
        if (!m_threadName.empty()) o.Str("thread_name", Trunc(m_threadName, 100));
        if (m_tts)                 o.Bool("tts", true);
        if (m_flags)               o.Int("flags", m_flags);
        if (m_noMentions)          o.Raw("allowed_mentions", "{\"parse\":[]}");
        if (!m_embeds.empty()) {
            std::string arr = "[";
            size_t n = (std::min)(m_embeds.size(), (size_t)10);
            for (size_t i = 0; i < n; ++i) { if (i) arr += ","; arr += EmbedJson(m_embeds[i]); }
            o.Raw("embeds", arr + "]");
        }
        if (!m_files.empty()) {
            std::string arr = "[";
            for (size_t i = 0; i < m_files.size(); ++i) {
                if (i) arr += ",";
                JObj a;
                a.Int("id", (long long)i).Str("filename", m_files[i].name);
                if (!m_files[i].desc.empty()) a.Str("description", Trunc(m_files[i].desc, 1024));
                arr += a.End();
            }
            o.Raw("attachments", arr + "]");
        }
        return o.End();
    }

    // ============================================================ MARKDOWN HELPERS
    static std::string Bold(const std::string& s)       { return "**" + s + "**"; }
    static std::string Italic(const std::string& s)     { return "*" + s + "*"; }
    static std::string Underline(const std::string& s)  { return "__" + s + "__"; }
    static std::string Strike(const std::string& s)     { return "~~" + s + "~~"; }
    static std::string Code(const std::string& s)       { return "`" + s + "`"; }
    static std::string CodeBlock(const std::string& s, const std::string& lang = "") { return "```" + lang + "\n" + s + "\n```"; }
    static std::string Spoiler(const std::string& s)    { return "||" + s + "||"; }
    static std::string Quote(const std::string& s)      { return "> " + s; }
    static std::string Link(const std::string& text, const std::string& url) { return "[" + text + "](" + url + ")"; }
    static std::string Mention(const std::string& userId)    { return "<@" + userId + ">"; }
    static std::string MentionRole(const std::string& id)    { return "<@&" + id + ">"; }
    static std::string MentionChannel(const std::string& id) { return "<#" + id + ">"; }
    static std::string Emoji(const std::string& name, const std::string& id) { return "<:" + name + ":" + id + ">"; }
    // Discord-rendered time. style: 't','T','d','D','f','F','R' (R = "5 minutes ago")
    static std::string Timestamp(time_t unixSeconds, char style = 'R') {
        return "<t:" + std::to_string((long long)unixSeconds) + ":" + std::string(1, style) + ">";
    }
    static std::string Now() { return Timestamp(time(nullptr), 'T'); }

private:
    // ------------------------------------------------------------ state
    std::string m_url, m_content, m_username, m_avatar, m_threadId, m_threadName, m_lastMessageId;
    std::vector<Embed> m_embeds;
    std::vector<Attachment> m_files;
    bool m_tts = false, m_noMentions = false, m_autoRetry = true;
    int  m_flags = 0;
    Result m_last;

    Embed& E() {                       // current embed (creates one if you forgot NewEmbed)
        if (m_embeds.empty()) m_embeds.push_back(Embed());
        return m_embeds.back();
    }
    void ResetMessage() {
        m_content.clear(); m_threadName.clear();
        m_embeds.clear();  m_files.clear();
        m_tts = false; m_noMentions = false; m_flags = 0;
    }
    bool HasPayload() const { return !m_content.empty() || !m_embeds.empty() || !m_files.empty(); }
    void Store(const Result& r) {
        m_last = r;
        if (!r.messageId.empty()) m_lastMessageId = r.messageId;
    }
    bool Run(const char* method, const std::string& messageId) {
        if (!HasPayload()) { m_last = Result(); m_last.error = "Nothing to send"; return false; }
        Request rq = Build(method, messageId);
        ResetMessage();
        Result r = Http(rq, m_autoRetry);
        Store(r);
        return r.ok;
    }

    // ------------------------------------------------------------ request building
    Request Build(const std::string& method, const std::string& messageId) const {
        Request rq;
        rq.method = method;
        std::string base = m_url;
        if (!messageId.empty()) base += "/messages/" + messageId;
        std::string q;
        if (method == "POST") q = "wait=true";                       // so Discord returns the message (we read its id)
        if (!m_threadId.empty()) { if (!q.empty()) q += "&"; q += "thread_id=" + m_threadId; }
        rq.url = q.empty() ? base : base + "?" + q;

        std::string json = BuildJson();
        if (m_files.empty()) {
            rq.contentType = "application/json";
            rq.body = json;
            return rq;
        }
        // multipart/form-data: payload_json + files[N]
        std::string b = "----DWHT" + std::to_string((unsigned long long)GetTickCount64()) + std::to_string(rand());
        rq.contentType = "multipart/form-data; boundary=" + b;
        std::string& body = rq.body;
        body += "--" + b + "\r\nContent-Disposition: form-data; name=\"payload_json\"\r\n"
                "Content-Type: application/json\r\n\r\n" + json + "\r\n";
        for (size_t i = 0; i < m_files.size(); ++i) {
            body += "--" + b + "\r\nContent-Disposition: form-data; name=\"files[" + std::to_string(i) +
                    "]\"; filename=\"" + m_files[i].name + "\"\r\nContent-Type: " + m_files[i].mime + "\r\n\r\n";
            body += m_files[i].data;
            body += "\r\n";
        }
        body += "--" + b + "--\r\n";
        return rq;
    }

    static std::string EmbedJson(const Embed& e) {
        JObj o;
        if (!e.title.empty()) o.Str("title", Trunc(e.title, 256));
        if (!e.text.empty())  o.Str("description", Trunc(e.text, 4096));
        if (!e.url.empty())   o.Str("url", e.url);
        o.Int("color", e.color & 0xFFFFFF);
        if (!e.timestamp.empty()) o.Str("timestamp", e.timestamp);
        if (!e.footer.empty()) {
            JObj f; f.Str("text", Trunc(e.footer, 2048));
            if (!e.footerIcon.empty()) f.Str("icon_url", e.footerIcon);
            o.Raw("footer", f.End());
        }
        if (!e.authorName.empty()) {
            JObj a; a.Str("name", Trunc(e.authorName, 256));
            if (!e.authorUrl.empty())  a.Str("url", e.authorUrl);
            if (!e.authorIcon.empty()) a.Str("icon_url", e.authorIcon);
            o.Raw("author", a.End());
        }
        if (!e.thumb.empty()) { JObj t; t.Str("url", e.thumb); o.Raw("thumbnail", t.End()); }
        if (!e.image.empty()) { JObj t; t.Str("url", e.image); o.Raw("image", t.End()); }
        if (!e.fields.empty()) {
            std::string arr = "[";
            size_t n = (std::min)(e.fields.size(), (size_t)25);
            for (size_t i = 0; i < n; ++i) {
                if (i) arr += ",";
                JObj f;
                f.Str("name", Trunc(e.fields[i].name, 256)).Str("value", Trunc(e.fields[i].value, 1024))
                 .Bool("inline", e.fields[i].inl);
                arr += f.End();
            }
            o.Raw("fields", arr + "]");
        }
        return o.End();
    }

    // ------------------------------------------------------------ attachments
    // Returns the final (sanitized, unique) filename, or "" if it could not be added.
    std::string AddAttachment(std::string name, const std::string& data, std::string mime,
                              const std::string& desc, bool spoiler) {
        if (m_files.size() >= 10) { m_last.error = "Discord allows max 10 files per message"; return ""; }
        if (data.empty())         { m_last.error = "Attachment is empty: " + name; return ""; }
        if (name.empty()) name = "file";
        for (size_t i = 0; i < name.size(); ++i) {
            unsigned char c = (unsigned char)name[i];
            if (!(isalnum(c) && c < 128) && c != '.' && c != '_' && c != '-') name[i] = '_';
        }
        if (spoiler) name = "SPOILER_" + name;
        for (size_t i = 0; i < m_files.size(); ++i)
            if (m_files[i].name == name) { name = std::to_string(m_files.size()) + "_" + name; break; }
        if (mime.empty()) mime = MimeFor(name);
        Attachment a; a.name = name; a.mime = mime; a.desc = desc; a.data = data;
        m_files.push_back(a);
        return name;
    }

    bool LoadFileBytes(const std::string& path, std::string& out) {
        FILE* f = _wfopen(Widen(path).c_str(), L"rb");
        if (!f) { m_last.error = "Could not open file: " + path; return false; }
        fseek(f, 0, SEEK_END);
        long sz = ftell(f);
        fseek(f, 0, SEEK_SET);
        if (sz <= 0 || (size_t)sz > 25u * 1024u * 1024u) {
            fclose(f);
            m_last.error = (sz <= 0 ? "File is empty: " : "File too large (25 MB max): ") + path;
            return false;
        }
        out.resize((size_t)sz);
        size_t got = fread(&out[0], 1, (size_t)sz, f);
        fclose(f);
        if (got != (size_t)sz) { m_last.error = "Could not read file: " + path; return false; }
        return true;
    }

    static std::string BaseName(const std::string& p) {
        size_t s = p.find_last_of("/\\");
        return s == std::string::npos ? p : p.substr(s + 1);
    }

    static std::string MimeFor(const std::string& name) {
        size_t d = name.find_last_of('.');
        std::string x = d == std::string::npos ? "" : name.substr(d + 1);
        for (size_t i = 0; i < x.size(); ++i) x[i] = (char)tolower((unsigned char)x[i]);
        if (x == "png")  return "image/png";
        if (x == "jpg" || x == "jpeg") return "image/jpeg";
        if (x == "gif")  return "image/gif";
        if (x == "webp") return "image/webp";
        if (x == "bmp")  return "image/bmp";
        if (x == "mp4")  return "video/mp4";
        if (x == "webm") return "video/webm";
        if (x == "mp3")  return "audio/mpeg";
        if (x == "wav")  return "audio/wav";
        if (x == "txt" || x == "log") return "text/plain";
        if (x == "json") return "application/json";
        if (x == "csv")  return "text/csv";
        if (x == "zip")  return "application/zip";
        return "application/octet-stream";
    }

    // ------------------------------------------------------------ text helpers
    static std::string Q(const std::string& s) {           // JSON string literal (input UTF-8)
        std::string o = "\"";
        for (size_t i = 0; i < s.size(); ++i) {
            unsigned char c = (unsigned char)s[i];
            switch (c) {
                case '"':  o += "\\\""; break;
                case '\\': o += "\\\\"; break;
                case '\n': o += "\\n";  break;
                case '\r': o += "\\r";  break;
                case '\t': o += "\\t";  break;
                default:
                    if (c < 0x20) { char b[8]; sprintf_s(b, sizeof(b), "\\u%04x", c); o += b; }
                    else o += (char)c;
            }
        }
        return o + "\"";
    }

    // Cuts to maxChars characters (not bytes), never in the middle of a UTF-8 character.
    static std::string Trunc(const std::string& s, size_t maxChars) {
        size_t chars = 0, i = 0;
        for (; i < s.size(); ++i) {
            if (((unsigned char)s[i] & 0xC0) != 0x80) {
                if (chars == maxChars) break;
                ++chars;
            }
        }
        return s.substr(0, i);
    }

    static std::string Iso8601(time_t t) {
        tm g = {};
        gmtime_s(&g, &t);
        char b[32];
        strftime(b, sizeof(b), "%Y-%m-%dT%H:%M:%SZ", &g);
        return b;
    }

    static std::wstring Widen(const std::string& s) {
        if (s.empty()) return L"";
        int n = MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), nullptr, 0);
        std::wstring w((size_t)n, L'\0');
        MultiByteToWideChar(CP_UTF8, 0, s.c_str(), (int)s.size(), &w[0], n);
        return w;
    }

    // Reads a top-level string value like "id":"123" out of a JSON object.
    static std::string JsonTopString(const std::string& j, const std::string& key) {
        int depth = 0;
        size_t i = 0;
        while (i < j.size()) {
            char c = j[i];
            if (c == '{' || c == '[') { ++depth; ++i; }
            else if (c == '}' || c == ']') { --depth; ++i; }
            else if (c == '"') {
                size_t s = ++i;
                while (i < j.size() && j[i] != '"') { if (j[i] == '\\') ++i; ++i; }
                std::string tok = j.substr(s, i - s);
                ++i;
                if (depth == 1 && tok == key) {
                    size_t k = i;
                    while (k < j.size() && j[k] == ' ') ++k;
                    if (k < j.size() && j[k] == ':') {
                        ++k;
                        while (k < j.size() && j[k] == ' ') ++k;
                        if (k < j.size() && j[k] == '"') {
                            size_t e = ++k;
                            while (e < j.size() && j[e] != '"') { if (j[e] == '\\') ++e; ++e; }
                            return j.substr(k, e - k);
                        }
                    }
                }
            } else ++i;
        }
        return "";
    }

    static double RetryAfterSeconds(const std::string& j) {
        size_t p = j.find("\"retry_after\"");
        if (p == std::string::npos) return 1.0;
        p = j.find(':', p);
        if (p == std::string::npos) return 1.0;
        double v = atof(j.c_str() + p + 1);
        if (v < 0.0) v = 0.0;
        if (v > 10.0) v = 10.0;
        return v;
    }

    // ------------------------------------------------------------ HTTP (WinHTTP)
    static Result Http(const Request& rq, bool autoRetry) {
        Result r;
        std::wstring wurl = Widen(rq.url);
        wchar_t host[256] = {}, path[2048] = {}, extra[1024] = {};
        URL_COMPONENTS uc = {};
        uc.dwStructSize = sizeof(uc);
        uc.lpszHostName = host;   uc.dwHostNameLength  = 256;
        uc.lpszUrlPath = path;    uc.dwUrlPathLength   = 2048;
        uc.lpszExtraInfo = extra; uc.dwExtraInfoLength = 1024;
        if (!WinHttpCrackUrl(wurl.c_str(), (DWORD)wurl.size(), 0, &uc)) { r.error = "Invalid webhook URL"; return r; }

        HINTERNET ses = WinHttpOpen(L"DWHT/2.0", WINHTTP_ACCESS_TYPE_AUTOMATIC_PROXY,
                                    WINHTTP_NO_PROXY_NAME, WINHTTP_NO_PROXY_BYPASS, 0);
        if (!ses) { r.error = "WinHttpOpen failed"; return r; }
        WinHttpSetTimeouts(ses, 10000, 10000, 60000, 60000);

        HINTERNET con = WinHttpConnect(ses, host, uc.nPort, 0);
        if (!con) { r.error = "Could not connect"; WinHttpCloseHandle(ses); return r; }

        std::wstring fullPath = std::wstring(path) + extra;
        std::wstring wmethod = Widen(rq.method);
        DWORD flags = (uc.nScheme == INTERNET_SCHEME_HTTPS) ? WINHTTP_FLAG_SECURE : 0;
        std::wstring hdr = rq.contentType.empty() ? L"" : L"Content-Type: " + Widen(rq.contentType);

        for (int attempt = 0; attempt < 4; ++attempt) {
            HINTERNET req = WinHttpOpenRequest(con, wmethod.c_str(), fullPath.c_str(), nullptr,
                                               WINHTTP_NO_REFERER, WINHTTP_DEFAULT_ACCEPT_TYPES, flags);
            if (!req) { r.error = "WinHttpOpenRequest failed"; break; }

            BOOL sent = WinHttpSendRequest(req,
                hdr.empty() ? WINHTTP_NO_ADDITIONAL_HEADERS : hdr.c_str(),
                hdr.empty() ? 0 : (DWORD)-1L,
                rq.body.empty() ? WINHTTP_NO_REQUEST_DATA : (LPVOID)rq.body.data(),
                (DWORD)rq.body.size(), (DWORD)rq.body.size(), 0);

            if (!sent || !WinHttpReceiveResponse(req, nullptr)) {
                r.error = "Network error " + std::to_string((unsigned long)GetLastError());
                WinHttpCloseHandle(req);
                break;
            }

            DWORD code = 0, sz = sizeof(code);
            WinHttpQueryHeaders(req, WINHTTP_QUERY_STATUS_CODE | WINHTTP_QUERY_FLAG_NUMBER,
                                WINHTTP_HEADER_NAME_BY_INDEX, &code, &sz, WINHTTP_NO_HEADER_INDEX);
            r.status = (int)code;

            std::string resp;
            DWORD avail = 0;
            while (WinHttpQueryDataAvailable(req, &avail) && avail) {
                std::string chunk(avail, '\0');
                DWORD got = 0;
                if (!WinHttpReadData(req, &chunk[0], avail, &got) || !got) break;
                resp.append(chunk, 0, got);
            }
            WinHttpCloseHandle(req);
            r.response = resp;

            if (code == 429 && autoRetry && attempt < 3) {       // rate limited: wait what Discord says, retry
                Sleep((DWORD)(RetryAfterSeconds(resp) * 1000.0) + 100);
                continue;
            }
            r.ok = (code >= 200 && code < 300);
            if (r.ok) r.messageId = JsonTopString(resp, "id");
            else      r.error = "HTTP " + std::to_string((int)code) + ": " + resp;
            break;
        }
        WinHttpCloseHandle(con);
        WinHttpCloseHandle(ses);
        return r;
    }

#ifdef DWHT_SCREENSHOT
    // ------------------------------------------------------------ screenshot (GDI+)
    static bool CaptureScreenPng(std::string& out) {
        Gdiplus::GdiplusStartupInput gi;
        ULONG_PTR tok = 0;
        if (Gdiplus::GdiplusStartup(&tok, &gi, nullptr) != Gdiplus::Ok) return false;
        bool ok = false;
        {
            int x = GetSystemMetrics(SM_XVIRTUALSCREEN), y = GetSystemMetrics(SM_YVIRTUALSCREEN);
            int w = GetSystemMetrics(SM_CXVIRTUALSCREEN), h = GetSystemMetrics(SM_CYVIRTUALSCREEN);
            HDC sc = GetDC(nullptr);
            HDC mem = CreateCompatibleDC(sc);
            HBITMAP bmp = CreateCompatibleBitmap(sc, w, h);
            HGDIOBJ old = SelectObject(mem, bmp);
            BitBlt(mem, 0, 0, w, h, sc, x, y, SRCCOPY | CAPTUREBLT);
            SelectObject(mem, old);

            UINT num = 0, size = 0;
            Gdiplus::GetImageEncodersSize(&num, &size);
            if (num && size) {
                std::vector<char> buf(size);
                Gdiplus::ImageCodecInfo* enc = (Gdiplus::ImageCodecInfo*)buf.data();
                Gdiplus::GetImageEncoders(num, size, enc);
                CLSID png = {};
                bool found = false;
                for (UINT i = 0; i < num; ++i)
                    if (wcscmp(enc[i].MimeType, L"image/png") == 0) { png = enc[i].Clsid; found = true; break; }
                if (found) {
                    Gdiplus::Bitmap bm(bmp, nullptr);
                    IStream* st = nullptr;
                    if (CreateStreamOnHGlobal(nullptr, TRUE, &st) == S_OK) {
                        if (bm.Save(st, &png, nullptr) == Gdiplus::Ok) {
                            STATSTG ss = {};
                            HGLOBAL hg = nullptr;
                            if (st->Stat(&ss, STATFLAG_NONAME) == S_OK && GetHGlobalFromStream(st, &hg) == S_OK) {
                                void* p = GlobalLock(hg);
                                if (p) {
                                    out.assign((const char*)p, (size_t)ss.cbSize.QuadPart);
                                    GlobalUnlock(hg);
                                    ok = !out.empty();
                                }
                            }
                        }
                        st->Release();
                    }
                }
            }
            DeleteObject(bmp);
            DeleteDC(mem);
            ReleaseDC(nullptr, sc);
        }
        Gdiplus::GdiplusShutdown(tok);
        return ok;
    }
#endif
};
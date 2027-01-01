#include "longer.h"

#include <algorithm>
#include <utility>

namespace {

bool isLetter(wchar_t c)
{
    if (c < 0x80)
        return (c >= L'a' && c <= L'z') || (c >= L'A' && c <= L'Z');
    // Without signs and arrows, the brackets and points of East Asian texts, and halves of letters
    return c >= 0xC0 && c != 0xD7 && c != 0xF7 && !(c >= 0x2000 && c < 0x2C00) && !(c >= 0x3000 && c < 0x3040 && c != 0x3005) && !(c >= 0xD800 && c < 0xF900)
        && !(c >= 0xFE00 && c < 0xFE70) && !(c >= 0xFF00 && c < 0xFF21) && c < 0xFFE0;
}

// What the program replaces: %s, %-3.2lf, %1!s! and {0}. Returns the position behind it, or "at" when there is nothing.
std::size_t behindPlace(const std::wstring& s, std::size_t at)
{
    if (s[at] == L'{') {
        const std::size_t end = s.find(L'}', at);
        return end == std::wstring::npos ? at : end + 1;
    }
    if (s[at] != L'%' || at + 1 == s.size())
        return at;
    std::size_t i = at + 1;
    if (s[i] == L'%')
        return i + 1;
    while (i < s.size() && std::wstring(L"0123456789-+#.*").find(s[i]) != std::wstring::npos)
        ++i;
    if (i < s.size() && s[i] == L'!') {
        const std::size_t end = s.find(L'!', i + 1);
        return end == std::wstring::npos ? i : end + 1;
    }
    if (i > at + 1 && s[i - 1] >= L'0' && s[i - 1] <= L'9' && (i == s.size() || !isLetter(s[i])))
        return i;       // %1
    while (i < s.size() && std::wstring(L"hlLIwzjt0123456789").find(s[i]) != std::wstring::npos)
        ++i;
    return std::min(i + 1, s.size());
}

bool forTheProgram(const std::wstring& s)
{
    if (s.size() > 4000 || s.find(L'\0') != std::wstring::npos || s.find_first_of(L"|\\") != std::wstring::npos || s.find(L"://") != std::wstring::npos)
        return true;
    for (std::size_t i = 0; i + 1 < s.size(); ++i)      // <a>, but not "< Back"
        if (s[i] == L'<' && (s[i + 1] == L'/' || isLetter(s[i + 1])))
            return true;
    // The form of a date or a time, like "dddd, d MMMM yyyy"
    bool twice = false, others = false;
    for (std::size_t i = 0; i < s.size(); ++i)
        if (isLetter(s[i])) {
            others |= std::wstring(L"dMyHhmst").find(s[i]) == std::wstring::npos;
            twice |= i && s[i] == s[i - 1];
        }
    if (twice && !others)
        return true;
    if (s.find_first_of(L" \n") != std::wstring::npos)
        return false;
    // One word: a name with a point, a line or a digit in it, or with a capital letter after a small one. Some languages have
    // no spaces, so digits say nothing there.
    const bool ascii = std::all_of(s.begin(), s.end(), [](wchar_t c) { return c < 0x80; });
    for (std::size_t i = 0; i < s.size(); ++i) {
        if ((ascii && (s[i] == L'_' || s[i] == L',' || (s[i] >= L'0' && s[i] <= L'9'))) || (s[i] == L'.' && i + 1 < s.size() && s[i + 1] != L'.'))
            return true;
        if (i && s[i] >= L'A' && s[i] <= L'Z' && s[i - 1] >= L'a' && s[i - 1] <= L'z')
            return true;
    }
    return false;
}

// One line without its end. Returns false when there is nothing to add.
bool line(const std::wstring& s, int percent, std::wstring& out, std::wstring& tail, std::wstring& added, bool& hasPlace)
{
    std::wstring letters;       // what may be repeated
    std::size_t length = 0, count = 0;
    for (std::size_t i = 0; i < s.size();) {
        if (const std::size_t next = behindPlace(s, i); next != i) {
            hasPlace |= next != i + 2 || s[i + 1] != L'%';
            length += 2;
            i = next;
            continue;
        }
        const wchar_t c = s[i++];
        if (c == L'&')
            continue;
        ++length;
        if (isLetter(c)) {
            letters += c;
            ++count;
        } else if (c == L' ' && !letters.empty() && letters.back() != L' ') {
            letters += c;
        }
    }
    if (count < 2)
        return false;
    while (letters.back() == L' ')
        letters.pop_back();
    const bool words = s.find(L' ') != std::wstring::npos;
    std::size_t end = s.size();     // "Folder:" and "Open..." keep their ends
    while (end && std::wstring(L" .:;,!?)>\x2026\xFF1A\x3002").find(s[end - 1]) != std::wstring::npos)
        --end;
    const std::size_t more = std::max<std::size_t>((length * static_cast<std::size_t>(percent) + 99) / 100, 2);
    std::wstring extra;
    if (words)
        letters += L' ', extra = L" ";
    for (std::size_t i = 0; extra.size() < more; ++i)
        extra += letters[i % letters.size()];
    if (extra.back() == L' ')
        extra.back() = letters.front();
    tail = s.substr(end);
    added = extra + tail;
    out = s.substr(0, end) + added;
    return true;
}

using Words = std::vector<std::uint16_t>;

class Reader {
public:
    Reader(const std::uint16_t* data, std::size_t words) : data_(data), size_(words) {}

    bool ok() const { return ok_; }
    std::size_t at() const { return at_; }
    std::uint16_t word()
    {
        if (at_ >= size_) {
            ok_ = false;
            return 0;
        }
        return data_[at_++];
    }
    std::uint32_t both()
    {
        const std::uint32_t low = word();
        return low | static_cast<std::uint32_t>(word()) << 16;
    }
    void skip(std::size_t words)
    {
        if (words > size_ - at_)
            ok_ = false;
        else
            at_ += words;
    }
    void align() { at_ += at_ & 1 && at_ < size_ ? 1 : 0; }
    const std::uint16_t* from(std::size_t at) const { return data_ + at; }

private:
    const std::uint16_t* data_;
    std::size_t size_, at_ = 0;
    bool ok_ = true;
};

// A name in a template: nothing, a number, or a text
struct Name {
    Words raw;
    int number = -1;
    std::wstring text;
};

Name name(Reader& in)
{
    Name n;
    const std::size_t begin = in.at();
    std::uint16_t w = in.word();
    if (w == 0xFFFF) {
        n.number = in.word();
    } else {
        for (; w && in.ok(); w = in.word())
            n.text += static_cast<wchar_t>(w);
    }
    if (in.ok())
        n.raw.assign(in.from(begin), in.from(in.at()));
    return n;
}

void put(Words& out, const std::wstring& text)
{
    for (const wchar_t c : text)
        out.push_back(static_cast<std::uint16_t>(c));
}

void putTitle(Words& out, const Name& title, bool change, int percent, std::vector<LongerText>& changes)
{
    LongerText t;
    t.before = title.text;
    if (!change || title.number >= 0 || !makeLonger(t, percent)) {
        out.insert(out.end(), title.raw.begin(), title.raw.end());
        return;
    }
    put(out, t.after);
    out.push_back(0);
    changes.push_back(std::move(t));
}

bool showsItsTitle(const Name& cls, std::uint32_t style)
{
    std::wstring lower;
    for (const wchar_t c : cls.text)
        lower += c >= L'A' && c <= L'Z' ? static_cast<wchar_t>(c + 32) : c;
    if (cls.number == 0x80 || lower == L"button")
        return true;
    const std::uint32_t type = style & 0x1F;    // an icon and a bitmap are named by the title
    return (cls.number == 0x82 || lower == L"static") && type != 3 && type != 14 && type != 15;
}

} // namespace

bool makeLonger(LongerText& t, int percent)
{
    const std::wstring& s = t.before;
    t.after.clear();
    t.tail.clear();
    t.added.clear();
    if (forTheProgram(s))
        return false;
    bool any = false, hasPlace = false;
    for (std::size_t at = 0; at <= s.size();) {
        const std::size_t end = std::min(s.find_first_of(L"\r\n\t", at), s.size());
        const std::wstring part = s.substr(at, end - at);
        std::wstring out;
        const bool key = at && s[at - 1] == L'\t';       // "Ctrl+S" in a menu
        if (!key && line(part, percent, out, t.tail, t.added, hasPlace)) {
            any = true;
            t.after += out;
        } else {
            t.after += part;
        }
        if (end < s.size())
            t.after += s[end];
        at = end + 1;
    }
    if (!any || !hasPlace || s.find_first_of(L"\r\n\t") != std::wstring::npos)
        t.tail.clear(), t.added.clear();
    if (!any)
        t.after.clear();
    return any;
}

std::vector<std::uint16_t> longerDialog(const std::uint16_t* data, std::size_t words, int percent, std::vector<LongerText>& changes)
{
    Reader in(data, words);
    std::vector<LongerText> found;
    const std::uint16_t first = in.word(), second = in.word();
    const bool extended = first == 1 && second == 0xFFFF;
    std::uint32_t style = first | static_cast<std::uint32_t>(second) << 16;
    if (extended) {
        in.skip(4);
        style = in.both();
    } else {
        in.skip(2);
    }
    const int items = in.word();
    in.skip(4);
    name(in);       // menu
    name(in);       // class
    if (!in.ok())
        return {};
    Words out(data, data + in.at());
    putTitle(out, name(in), true, percent, found);
    if (style & 0x40) {     // DS_SETFONT
        const std::size_t begin = in.at();
        in.skip(extended ? 3 : 1);
        name(in);
        if (in.ok())
            out.insert(out.end(), data + begin, data + in.at());
    }
    for (int i = 0; i < items && in.ok(); ++i) {
        in.align();
        if (out.size() & 1)
            out.push_back(0);
        const std::size_t begin = in.at();
        if (extended)
            in.skip(4);
        const std::uint32_t itemStyle = in.both();
        in.skip(extended ? 6 : 7);
        const Name cls = name(in);
        if (!in.ok())
            return {};
        out.insert(out.end(), data + begin, data + in.at());
        putTitle(out, name(in), showsItsTitle(cls, itemStyle), percent, found);
        const std::size_t extra = in.at();
        const std::uint16_t bytes = in.word();
        if (bytes & 1)
            return {};
        in.skip(bytes / 2);
        if (in.ok())
            out.insert(out.end(), data + extra, data + in.at());
    }
    if (!in.ok() || found.empty())
        return {};
    changes.insert(changes.end(), found.begin(), found.end());
    return out;
}

std::vector<std::uint16_t> longerStrings(const std::uint16_t* data, std::size_t words, int percent, std::vector<LongerText>& changes)
{
    Reader in(data, words);
    std::vector<LongerText> found;
    Words out;
    for (int i = 0; i < 16; ++i) {
        const std::size_t length = in.word(), begin = in.at();
        in.skip(length);
        if (!in.ok())
            return {};
        LongerText t;
        for (std::size_t k = 0; k < length; ++k)
            t.before += static_cast<wchar_t>(data[begin + k]);
        if (makeLonger(t, percent)) {
            out.push_back(static_cast<std::uint16_t>(t.after.size()));
            put(out, t.after);
            found.push_back(std::move(t));
        } else {
            out.push_back(static_cast<std::uint16_t>(length));
            out.insert(out.end(), data + begin, data + begin + length);
        }
    }
    if (found.empty())
        return {};
    changes.insert(changes.end(), found.begin(), found.end());
    return out;
}

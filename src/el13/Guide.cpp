#include "Guide.h"
#include "Names.h"

using namespace rack;

namespace el13 {

namespace {

struct Page
{
    std::string name, title, about, text; // the text without its head
};

std::string after(const std::string& head, const std::string& key)
{
    const std::size_t from = head.find("\n" + key + ": ");
    if (from == std::string::npos)
        return "";
    const std::size_t start = from + key.size() + 3;
    return head.substr(start, head.find('\n', start) - start);
}

std::vector<Page> read(const std::string& folder)
{
    std::vector<Page> pages;
    for (const std::string& path : system::getEntries(folder, 4))
    {
        if (system::getExtension(path) != ".md")
            continue;
        const std::vector<std::uint8_t> bytes = system::readFile(path);
        const std::string whole(bytes.begin(), bytes.end());
        const std::size_t end = whole.find("\n---", 3);
        if (whole.compare(0, 3, "---") != 0 || end == std::string::npos)
            continue;
        const std::string head = whole.substr(0, end);
        std::string name = path.substr(folder.size() + 1);
        std::replace(name.begin(), name.end(), '\\', '/');
        pages.push_back({ name.substr(0, name.size() - 3), after(head, "title"), after(head, "description"), whole.substr(whole.find('\n', end + 1) + 1) });
    }
    // How to work here comes first.
    std::sort(pages.begin(), pages.end(), [](const Page& a, const Page& b) {
        const bool isA = a.name == "rack/working-together", isB = b.name == "rack/working-together", inA = a.name.compare(0, 5, "rack/") == 0, inB = b.name.compare(0, 5, "rack/") == 0;
        return isA != isB ? isA : inA != inB ? inA : a.name < b.name;
    });
    return pages;
}

json_t* asJson(const std::vector<const Page*>& pages)
{
    json_t* list = json_array();
    for (const Page* p : pages)
        json_array_append_new(list, json_pack("{s:s,s:s,s:s}", "page", p->name.c_str(), "title", p->title.c_str(), "about", p->about.c_str()));
    return list;
}

} // namespace

Json guide(json_t* arguments, const std::string& folder)
{
    only(arguments, "", { "page", "words" });
    const std::vector<Page> pages = read(folder);
    const std::string wanted = textIn(arguments, "page");
    if (!wanted.empty())
    {
        for (auto& p : pages) // only what is in the list: a name is never a path of its own
            if (p.name == wanted)
                return Json(json_pack("{s:s,s:s}", "title", p.title.c_str(), "text", p.text.c_str()));
        throw Refused { "no-such-page", "page", "there is no page \"" + wanted + "\". guide without arguments lists them" };
    }
    std::vector<std::string> words;
    for (auto& w : string::split(string::lowercase(textIn(arguments, "words")), " "))
        if (!w.empty())
            words.push_back(w);
    std::vector<std::pair<int, const Page*>> found;
    for (auto& p : pages)
    {
        const std::string head = string::lowercase(p.name + " " + p.title + " " + p.about), text = string::lowercase(p.text);
        int score = words.empty() ? 1 : 0;
        for (auto& w : words)
        {
            int times = 0;
            for (std::size_t at = text.find(w); at != std::string::npos && times < 20; at = text.find(w, at + w.size()))
                ++times;
            score += (times ? 100 : 0) + times + (head.find(w) != std::string::npos ? 50 : 0);
        }
        if (score)
            found.push_back({ score, &p });
    }
    std::stable_sort(found.begin(), found.end(), [](const std::pair<int, const Page*>& a, const std::pair<int, const Page*>& b) { return a.first > b.first; });
    std::vector<const Page*> list;
    for (auto& f : found)
        if (words.empty() || list.size() < 8)
            list.push_back(f.second);
    return Json(json_pack("{s:s,s:o}", "note",
                          "Read rack/working-together first. The pages under music were written for CygnusX2, a workstation: what they say about its tools does not hold here, what "
                          "they say about music does. Labels say how sure a fact is: [standard], [study], [practice], [law], [inferred].",
                          "pages", asJson(list)));
}

} // namespace el13

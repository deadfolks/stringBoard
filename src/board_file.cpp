#include "board_file.h"
#include "str.h"

#include <windows.h>

#include <fstream>
#include <sstream>

namespace
{
    bool readFile (const fs::path& p, std::string& out)
    {
        std::ifstream in (p, std::ios::binary);
        if (! in) return false;
        std::ostringstream s;
        s << in.rdbuf();
        out = s.str();
        return ! in.bad();
    }

    // Write beside the file, then swap it in, so anyone reading the board
    // never catches it half-written.
    bool writeFile (const fs::path& p, const std::string& text)
    {
        auto temp = p;
        temp += L".tmp";
        {
            std::ofstream out (temp, std::ios::binary | std::ios::trunc);
            if (! out) return false;
            out << text;
            if (! out) return false;
        }
        return MoveFileExW (temp.c_str(), p.c_str(), MOVEFILE_REPLACE_EXISTING) != 0;
    }

    fs::file_time_type modified (const fs::path& p)
    {
        std::error_code ec;
        return fs::last_write_time (p, ec);
    }
}

void BoardFile::load (const fs::path& path, Board& board)
{
    file = path;
    board = Board();
    board.name = nameFromFile (file);
    loadProblem.clear();
    saveProblem.clear();
    notice.clear();
    lastSeen = modified (file);

    if (! fs::exists (file)) return;    // a new board

    const auto name = file.filename().wstring();
    std::string text;
    if (! readFile (file, text))
    {
        loadProblem = L"can't open " + name + L" (is another program holding it?). Trying again...";
        lastSeen = {};    // so changedOnDisk() stays true and the view keeps retrying
    }
    else if (auto parsed = json::parse (text); ! parsed.ok())
        loadProblem = L"can't read " + name + L" (" + str::widen (parsed.error)
                    + L"). Fix the file and it reloads; changes made here aren't saved until then.";
    else if (! board.fromJson (parsed.value))
        loadProblem = name + L" isn't a stringBoard file (it has no \"notes\" list), so it's left alone.";
}

bool BoardFile::save (const Board& board)
{
    if (! writable || file.empty() || ! readOk()) return true;    // nothing we're allowed to write

    std::error_code ec;
    fs::create_directories (file.parent_path(), ec);

    // Something else changed the file since we read it, and we're about to
    // write over that: keep their version beside ours.
    if (fs::exists (file) && changedOnDisk())
    {
        auto theirs = file;
        theirs += L".bak";
        if (fs::copy_file (file, theirs, fs::copy_options::overwrite_existing, ec))
            notice = file.filename().wstring() + L" was changed elsewhere while you were editing; that version is kept as "
                   + theirs.filename().wstring();
    }

    if (! writeFile (file, json::write (board.toJson())))
    {
        saveProblem = L"couldn't save " + file.filename().wstring() + L". Trying again...";
        return false;
    }
    saveProblem.clear();
    refreshMirror (board);
    lastSeen = modified (file);
    return true;
}

void BoardFile::refreshMirror (const Board& board)
{
    if (! writable || ! readOk()) return;
    auto md = file;
    md.replace_extension (L".md");
    writeFile (md, board.toMarkdown (file.filename().wstring()));
}

bool BoardFile::isBoard (const fs::path& path)
{
    std::string text;
    if (str::lower (path.extension().wstring()) != L".json" || ! readFile (path, text)) return false;
    auto parsed = json::parse (text);
    Board probe;
    return parsed.ok() && probe.fromJson (parsed.value);
}

bool BoardFile::changedOnDisk() const
{
    return modified (file) != lastSeen;
}

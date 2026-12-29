// One board file on disk, and the rules that keep it safe: never save over a
// file we couldn't read, never lose an edit made elsewhere, never leave a
// half-written file for anyone else to read.
#pragma once

#include "board.h"

#include <filesystem>
#include <string>

namespace fs = std::filesystem;

class BoardFile
{
public:
    // A read-only file (screenshots) loads but never writes.
    explicit BoardFile (bool writable) : writable (writable) {}

    // Fills `board` from the file; a missing file is a new, empty board.
    // On trouble the board stays empty and problem() says why.
    void load (const fs::path& file, Board& board);

    // False if the write failed; problem() then says so.
    bool save (const Board& board);
    void refreshMirror (const Board& board);    // rewrite only the .md

    // A JSON file with a "notes" list: one of ours, not some other program's.
    static bool isBoard (const fs::path& file);

    // Something else wrote the file since we last read or wrote it.
    bool changedOnDisk() const;

    const fs::path& path() const        { return file; }
    bool readOk() const                 { return loadProblem.empty(); }
    const std::wstring& problem() const { return ! loadProblem.empty() ? loadProblem : ! saveProblem.empty() ? saveProblem : notice; }

private:
    bool writable;
    fs::path file;
    fs::file_time_type lastSeen {};
    std::wstring loadProblem, saveProblem, notice;
};

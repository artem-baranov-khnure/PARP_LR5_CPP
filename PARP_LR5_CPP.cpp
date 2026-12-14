#define NOMINMAX

#include <iostream>
#include <vector>
#include <string>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <format>
#include <omp.h>
#include <windows.h>

using namespace std;

const int KEY_LEN = 15;
const int LINE_LEN = 64;
const int BLOCK_SIZE = 200000;  // keys of find.txt in memory at the same time
const int CHUNK = 1000;         // keys that a thread takes at once
const int REPEAT_COUNT = 5;
const int KEYS_COUNT = 500000;
const int FIND_COUNT = 500000;



// Common -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
double GetTimeMs() {
    return omp_get_wtime() * 1000;
}

void CutLine(char* Line) {
    int Length = (int)strlen(Line);

    while (Length > 0 && (Line[Length - 1] == '\n' || Line[Length - 1] == '\r')) {
        Length--;
        Line[Length] = 0;
    }
}

// https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/fopen-s-wfopen-s
FILE* OpenFile(const char* Name, const char* Mode) {
    FILE* File = NULL;
    fopen_s(&File, Name, Mode);

    if (File == NULL) {
        cerr << "cannot open file " << Name << endl;
        exit(1);
    }

    return File;
}

bool CompareFiles(const char* Name1, const char* Name2) {
    FILE* File1 = OpenFile(Name1, "rb");
    FILE* File2 = OpenFile(Name2, "rb");
    const size_t BUFFER_SIZE = 1 << 16;
    vector<char> Buffer1(BUFFER_SIZE), Buffer2(BUFFER_SIZE);
    size_t Count1, Count2;
    bool Same;

    do {
        Count1 = fread(Buffer1.data(), 1, BUFFER_SIZE, File1);
        Count2 = fread(Buffer2.data(), 1, BUFFER_SIZE, File2);
        Same = Count1 == Count2 && memcmp(Buffer1.data(), Buffer2.data(), Count1) == 0;
    } while (Same && Count1 > 0);

    fclose(File1);
    fclose(File2);

    return Same;
}



// Task 1 -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
const char ALPHABET[] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz";
const int ALPHABET_LEN = sizeof(ALPHABET) - 1;

int Rand32() {
    return ((rand() & 0x7FFF) << 15) | (rand() & 0x7FFF);
}

string RandomKey() {
    string Key(KEY_LEN, ' ');

    for (int i = 0; i < KEY_LEN; i++) {
        Key[i] = ALPHABET[Rand32() % ALPHABET_LEN];
    }

    return Key;
}

// https://en.cppreference.com/w/cpp/algorithm/unique
void GenerateKeysFile(const char* Name, int n, vector<string>& Keys) {
    Keys.resize(n);

    for (int i = 0; i < n; i++) {
        Keys[i] = RandomKey();
    }

    sort(Keys.begin(), Keys.end());
    Keys.erase(unique(Keys.begin(), Keys.end()), Keys.end());

    FILE* File = OpenFile(Name, "w");
    fprintf(File, "%d\n", (int)Keys.size());

    for (size_t i = 0; i < Keys.size(); i++) {
        fprintf(File, "%s\n", Keys[i].c_str());
    }

    fclose(File);
}

void GenerateSearchFile(const char* Name, int m, const vector<string>& Keys) {
    FILE* File = OpenFile(Name, "w");

    for (int i = 0; i < m; i++) {
        if (rand() % 2 == 0) {
            fprintf(File, "%s\n", Keys[Rand32() % Keys.size()].c_str());
        }
        else {
            fprintf(File, "%s\n", RandomKey().c_str());
        }
    }
    fclose(File);
}



// Task 2 -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
vector<string> LoadKeys(const char* Name) {
    FILE* File = OpenFile(Name, "r");
    char Line[LINE_LEN];
    fgets(Line, LINE_LEN, File);
    vector<string> Keys(atoi(Line));

    for (string& Key : Keys) {
        fgets(Line, LINE_LEN, File);
        CutLine(Line);
        Key = Line;
    }
    fclose(File);

    return Keys;
}

int ReadBlock(FILE* File, vector<string>& Block) {
    char Line[LINE_LEN];
    int Count = 0;

    while (Count < BLOCK_SIZE && fgets(Line, LINE_LEN, File)) {
        CutLine(Line);

        if (Line[0] == 0) {
            continue;
        }

        Block[Count] = Line;
        Count++;
    }

    return Count;
}

// "Лр-5.pdf", p. 3
void WriteBlock(FILE* File, const vector<string>& Block, const int* Res, int Count) {
    for (int i = 0; i < Count; i++) {
        if (Res[i] >= 0) {
            fprintf(File, "%s is found at index %d\n", Block[i].c_str(), Res[i]);
        }
        else {
            fprintf(File, "%s is NOT FOUND\n", Block[i].c_str());
        }
    }
}

// https://en.wikipedia.org/wiki/Binary_search
int BinarySearch(const vector<string>& Keys, const string& Key) {
    int Left = 0;
    int Right = (int)Keys.size() - 1;
    while (Left <= Right) {
        int Mid = (Left + Right) / 2;
        int Cmp = strcmp(Keys[Mid].c_str(), Key.c_str());

        if (Cmp == 0) {
            return Mid;
        }
        if (Cmp < 0) {
            Left = Mid + 1;
        }
        else {
            Right = Mid - 1;
        }
    }

    return -1;
}

// One block of find.txt: the index of Block[i] in Keys (or -1) is written to Res[i]
struct SearchData {
    const vector<string>& Keys;
    const vector<string>& Block;
    int* Res;
    int Count;
};

int SearchRange(const SearchData& Data, int Begin, int End) {
    int Found = 0;

    for (int i = Begin; i < End; i++) {
        Data.Res[i] = BinarySearch(Data.Keys, Data.Block[i]);
        if (Data.Res[i] >= 0) {
            Found++;
        }
    }

    return Found;
}

int SearchChunk(const SearchData& Data, int Begin) {
    return SearchRange(Data, Begin, min(Begin + CHUNK, Data.Count));
}

typedef int (*SearchFunction)(const SearchData& Data, int Threads);

int SearchSequential(const SearchData& Data, int) {
    return SearchRange(Data, 0, Data.Count);
}



// Task 3 -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
volatile LONG NextIndex = 0;
volatile LONG FoundCount = 0;
CRITICAL_SECTION CriticalSection;

// "Параллелизм150903_u.pdf", p. 150, 279
// https://learn.microsoft.com/en-us/windows/win32/api/winnt/nf-winnt-interlockedexchangeadd
DWORD WINAPI ThreadInterlocked(LPVOID Param) {
    const SearchData& Data = *(const SearchData*)Param;
    int LocalFound = 0;

    while (true) {
        int Begin = InterlockedExchangeAdd(&NextIndex, CHUNK);

        if (Begin >= Data.Count) {
            break;
        }
        LocalFound += SearchChunk(Data, Begin);
    }
    InterlockedExchangeAdd(&FoundCount, LocalFound);

    return 0;
}

// "Параллелизм150903_u.pdf", p. 150, 279, 291
// https://learn.microsoft.com/en-us/windows/win32/sync/using-critical-section-objects
DWORD WINAPI ThreadCriticalSection(LPVOID Param) {
    const SearchData& Data = *(const SearchData*)Param;
    int LocalFound = 0;

    while (true) {
        EnterCriticalSection(&CriticalSection);
        int Begin = NextIndex;
        NextIndex += CHUNK;
        LeaveCriticalSection(&CriticalSection);

        if (Begin >= Data.Count) {
            break;
        }
        LocalFound += SearchChunk(Data, Begin);
    }

    EnterCriticalSection(&CriticalSection);
    FoundCount += LocalFound;
    LeaveCriticalSection(&CriticalSection);

    return 0;
}

// "Параллелизм150903_u.pdf", p. 151, 247-249
int RunWinThreads(const SearchData& Data, int Threads, LPTHREAD_START_ROUTINE ThreadFun) {
    vector<HANDLE> hThread(Threads - 1);
    NextIndex = 0;
    FoundCount = 0;

    for (HANDLE& Handle : hThread) {
        Handle = CreateThread(0, 0, ThreadFun, (LPVOID)&Data, 0, 0);
    }
    ThreadFun((LPVOID)&Data);

    if (!hThread.empty()) {
        WaitForMultipleObjects((DWORD)hThread.size(), hThread.data(), true, INFINITE);
    }
    for (HANDLE Handle : hThread) {
        CloseHandle(Handle);
    }

    return FoundCount;
}

int SearchInterlocked(const SearchData& Data, int Threads) {
    return RunWinThreads(Data, Threads, ThreadInterlocked);
}

int SearchCriticalSection(const SearchData& Data, int Threads) {
    return RunWinThreads(Data, Threads, ThreadCriticalSection);
}



// Task 4 -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
// Between the blocks idle OpenMP threads keep spinning for some time and slow down ReadBlock and WriteBlock,
// so the total time is worse than with CreateThread. The environment variable OMP_WAIT_POLICY=passive,
// set before the program starts, turns this off

// https://learn.microsoft.com/en-us/cpp/parallel/openmp/reference/openmp-directives#critical
int SearchOmpCritical(const SearchData& Data, int Threads) {
    int Next = 0;
    int Found = 0;

#pragma omp parallel num_threads(Threads)
    {
        int LocalFound = 0;

        while (true) {
            int Begin;
#pragma omp critical(NextChunk)
            {
                Begin = Next;
                Next += CHUNK;
            }

            if (Begin >= Data.Count) {
                break;
            }
            LocalFound += SearchChunk(Data, Begin);
        }

#pragma omp critical(AddFound)
        Found += LocalFound;
    }

    return Found;
}

// https://learn.microsoft.com/en-us/cpp/parallel/openmp/reference/openmp-directives#atomic
// https://learn.microsoft.com/en-us/cpp/parallel/openmp/reference/openmp-clauses#schedule
int SearchOmpAtomic(const SearchData& Data, int Threads) {
    int Found = 0;

#pragma omp parallel num_threads(Threads)
    {
        int LocalFound = 0;

#pragma omp for schedule(dynamic) nowait
        for (int Begin = 0; Begin < Data.Count; Begin += CHUNK) {
            LocalFound += SearchChunk(Data, Begin);
        }

#pragma omp atomic
        Found += LocalFound;
    }

    return Found;
}



// Measurements -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
struct Version {
    const char* Name;
    SearchFunction Search;
};

const Version SEQUENTIAL = { "Sequential", SearchSequential };
const Version PARALLEL[] = {
    { "Interlocked", SearchInterlocked },
    { "CriticalSection", SearchCriticalSection },
    { "OpenMP critical", SearchOmpCritical },
    { "OpenMP atomic", SearchOmpAtomic } };

struct Measurement {
    int Threads;
    int Found;
    double Total;   // read + search + write, ms
    double Search;  // search only, ms
};

Measurement SearchFile(const vector<string>& Keys, const char* FindName, const char* OutName,
    SearchFunction Search, int Threads) {

    Measurement Result = {};
    Result.Threads = Threads;
    double Start = GetTimeMs();
    FILE* FileIn = OpenFile(FindName, "r");
    FILE* FileOut = OpenFile(OutName, "w");
    vector<string> Block(BLOCK_SIZE);
    vector<int> Res(BLOCK_SIZE);

    int Count;
    while ((Count = ReadBlock(FileIn, Block)) > 0) {
        double SearchStart = GetTimeMs();
        Result.Found += Search({ Keys, Block, Res.data(), Count }, Threads);
        Result.Search += GetTimeMs() - SearchStart;

        WriteBlock(FileOut, Block, Res.data(), Count);
    }

    fclose(FileIn);
    fclose(FileOut);
    Result.Total = GetTimeMs() - Start;

    return Result;
}

// "Параллелизм150903_u.pdf", p. 58
Measurement Measure(const vector<string>& Keys, const char* OutName, SearchFunction Search, int Threads) {
    Measurement Best = SearchFile(Keys, "find.txt", OutName, Search, Threads);

    for (int i = 1; i < REPEAT_COUNT; i++) {
        Measurement Current = SearchFile(Keys, "find.txt", OutName, Search, Threads);
        Best.Total = min(Best.Total, Current.Total);
        Best.Search = min(Best.Search, Current.Search);
    }

    return Best;
}

// "Параллелизм150903_u.pdf", p. 159
// https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsysteminfo
int GetCores() {
    SYSTEM_INFO si;
    GetSystemInfo(&si);

    return (int)si.dwNumberOfProcessors;
}



// Output -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
void PrintTitle(const string& Title) {
    cout << "\n\n=== " << Title << " " << string(90 - Title.size(), '=') << "\n\n";
}

void PrintHeader() {
    string Columns = format("{:>9}{:>9}{:>12}{:>10}", "Time, ms", "Speedup", "Efficiency", "Cost, ms");

    cout << "Logical processors: " << GetCores() << "\n\n";
    cout << format("{:<17}|{:>8} |{:^40} |{:^40} |\n", "", "", "Total (read + search + write)", "Search only");
    cout << format("{:<17}|{:>8} |{} |{} | Check\n", "Version", "Threads", Columns, Columns);
    cout << string(118, '-') << "\n";
}

// "Параллелизм150903_u.pdf", p. 46-47
string FormatIndicators(double SeqTime, double Time, int Threads) {
    double Speedup = SeqTime / Time;
    double Efficiency = Speedup / Threads;
    double Cost = Threads * Time;

    return format("{:>9.1f}{:>8.2f}x{:>11.1f}%{:>10.1f}", Time, Speedup, Efficiency * 100, Cost);
}

void PrintRow(const char* Name, const Measurement& Seq, const Measurement& M, bool Same) {
    cout << format("{:<17}|{:>8} |{} |{} | {}\n", Name, M.Threads,
        FormatIndicators(Seq.Total, M.Total, M.Threads),
        FormatIndicators(Seq.Search, M.Search, M.Threads),
        Same ? "OK" : "MISMATCH") << flush;
}



// Tests -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
void WriteText(const char* Name, const char* Text) {
    FILE* File = OpenFile(Name, "w");
    fputs(Text, File);
    fclose(File);
}

// "Лр-5.pdf", p. 3-4
void TestExample() {
    WriteText("example_keys.txt",
        "10\n"
        "123456789012345\nAABBCCDDEEFFGGH\nMMNNNNNNNNNNNNN\nMMNNNNNNNNNNNNO\nNNNNNNNNNN12345\n"
        "NNNNNNNNNN12346\nThis is a key22\naabbCCDDEEFFGGh\nmMNNNNNNNNNNNNN\nnot the lastkey\n");
    WriteText("example_find.txt",
        "MMNNNNNNNNNNNNN\nNOT the lastkey\nmMNNNNNNNNNNNNN\nAABBCCDDEEFFGGH\nAABBCCDDEEFFGG0\n");

    SearchFile(LoadKeys("example_keys.txt"), "example_find.txt", "example_result.txt", SearchSequential, 1);

    PrintTitle("Example from the task (example_result.txt)");
    FILE* File = OpenFile("example_result.txt", "r");
    char Line[LINE_LEN * 2];
    while (fgets(Line, sizeof(Line), File)) {
        cout << Line;
    }
    fclose(File);
}

void TestVersions() {
    vector<string> Keys;
    GenerateKeysFile("keys.txt", KEYS_COUNT, Keys);
    GenerateSearchFile("find.txt", FIND_COUNT, Keys);
    Keys = LoadKeys("keys.txt");

    Measurement Seq = Measure(Keys, "result_seq.txt", SEQUENTIAL.Search, 1);

    double FindMb = filesystem::file_size("find.txt") / (1024.0 * 1024.0);
    PrintTitle(format("{} keys in keys.txt, {} keys in find.txt ({:.1f} MB), {} found",
        Keys.size(), FIND_COUNT, FindMb, Seq.Found));
    PrintHeader();
    PrintRow(SEQUENTIAL.Name, Seq, Seq, true);

    for (const Version& V : PARALLEL) {
        Measurement M = Measure(Keys, "result_par.txt", V.Search, GetCores());
        bool Same = M.Found == Seq.Found && CompareFiles("result_seq.txt", "result_par.txt");
        PrintRow(V.Name, Seq, M, Same);
    }
}

int main()
{
    srand((unsigned int)time(NULL));
    InitializeCriticalSection(&CriticalSection);

    TestExample();
    TestVersions();

    DeleteCriticalSection(&CriticalSection);
    cout << endl;
    system("pause");

    return 0;
}

#define NOMINMAX

#include <iostream>
#include <iomanip>
#include <vector>
#include <string>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <windows.h>

using namespace std;

const int KEY_LEN = 15;
const int LINE_LEN = 64;
const int BLOCK_SIZE = 200000;
const int CHUNK = 1000;
const int REPEAT_COUNT = 5;



// "Параллелизм150903_u.pdf", p. 58
template <class Function>
double GetMinTime(Function&& f, int Count = REPEAT_COUNT) {
    double Min = 1.0e9;

    for (int i = 0; i < Count; i++) {
        auto Start = chrono::steady_clock::now();
        f();
        auto Finish = chrono::steady_clock::now();
        double Dif = chrono::duration<double>(Finish - Start).count();

        if (Min > Dif) {
            Min = Dif;
        }
    }

    return Min;
}

void CutLine(char* Line) {
    int Length = (int)strlen(Line);

    while (Length > 0 && (Line[Length - 1] == '\n' || Line[Length - 1] == '\r')) {
        Length--;
        Line[Length] = 0;
    }
}

// https://learn.microsoft.com/en-us/cpp/c-runtime-library/reference/fopen-s-wfopen-s
bool CompareFiles(const char* Name1, const char* Name2) {
    FILE* File1 = NULL;
    fopen_s(&File1, Name1, "rb");

    FILE* File2 = NULL;
    fopen_s(&File2, Name2, "rb");

    if (File1 == NULL || File2 == NULL) {
        if (File1 != NULL) {
            fclose(File1);
        }
        if (File2 != NULL) {
            fclose(File2);
        }

        return false;
    }

    const size_t BUFFER_SIZE = 1 << 16;
    vector<char> Buffer1(BUFFER_SIZE), Buffer2(BUFFER_SIZE);
    bool Same = true;

    while (Same) {
        size_t Count1 = fread(Buffer1.data(), 1, BUFFER_SIZE, File1);
        size_t Count2 = fread(Buffer2.data(), 1, BUFFER_SIZE, File2);

        if (Count1 != Count2 || memcmp(Buffer1.data(), Buffer2.data(), Count1) != 0) {
            Same = false;
        }
        if (Count1 == 0) {
            break;
        }
    }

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

    FILE* File = NULL;
    fopen_s(&File, Name, "w");
    fprintf(File, "%d\n", (int)Keys.size());

    for (size_t i = 0; i < Keys.size(); i++) {
        fprintf(File, "%s\n", Keys[i].c_str());
    }

    fclose(File);
}

void GenerateSearchFile(const char* Name, int m, const vector<string>& Keys) {
    FILE* File = NULL;
    fopen_s(&File, Name, "w");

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

// "Лр-5.pdf", p. 3-4
void WriteExampleFiles() {
    const char* Keys[10] = {
        "123456789012345", "AABBCCDDEEFFGGH", "MMNNNNNNNNNNNNN", "MMNNNNNNNNNNNNO",
        "NNNNNNNNNN12345", "NNNNNNNNNN12346", "This is a key22", "aabbCCDDEEFFGGh",
        "mMNNNNNNNNNNNNN", "not the lastkey" };
    const char* Find[5] = {
        "MMNNNNNNNNNNNNN", "NOT the lastkey", "mMNNNNNNNNNNNNN",
        "AABBCCDDEEFFGGH", "AABBCCDDEEFFGG0" };

    FILE* File = NULL;
    fopen_s(&File, "example_keys.txt", "w");
    fprintf(File, "10\n");

    for (int i = 0; i < 10; i++) {
        fprintf(File, "%s\n", Keys[i]);
    }
    fclose(File);

    fopen_s(&File, "example_find.txt", "w");

    for (int i = 0; i < 5; i++) {
        fprintf(File, "%s\n", Find[i]);
    }

    fclose(File);
}

void TestTask1(int n, int m) {
    vector<string> Keys;
    double TimeKeys = GetMinTime([&] { GenerateKeysFile("keys.txt", n, Keys); }, 1);
    double TimeFind = GetMinTime([&] { GenerateSearchFile("find.txt", m, Keys); }, 1);
    WriteExampleFiles();

    cout << "keys.txt:  " << Keys.size() << " keys,    time = " << TimeKeys * 1000 << " ms\n";
    cout << "find.txt:  " << m << " keys,    time = " << TimeFind * 1000 << " ms\n";
    cout << "example_keys.txt, example_find.txt - data from the task\n";
}



// Task 2 -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
bool LoadKeys(const char* Name, vector<string>& Keys) {
    FILE* File = NULL;
    fopen_s(&File, Name, "r");

    if (File == NULL) {
        return false;
    }

    char Line[LINE_LEN];
    fgets(Line, LINE_LEN, File);
    int n = atoi(Line);

    Keys.resize(n);
    for (int i = 0; i < n; i++) {
        fgets(Line, LINE_LEN, File);
        CutLine(Line);
        Keys[i] = Line;
    }
    fclose(File);

    return true;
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

double SearchTime = 0;

int SearchSequential(const vector<string>& Keys, const char* FindName, const char* OutName) {
    FILE* FileIn = NULL;
    fopen_s(&FileIn, FindName, "r");
    FILE* FileOut = NULL;
    fopen_s(&FileOut, OutName, "w");
    vector<string> Block(BLOCK_SIZE);
    vector<int> Res(BLOCK_SIZE);
    int Found = 0;
    SearchTime = 0;

    int Count;
    while ((Count = ReadBlock(FileIn, Block)) > 0) {
        auto Start = chrono::steady_clock::now();
        for (int i = 0; i < Count; i++) {
            Res[i] = BinarySearch(Keys, Block[i]);

            if (Res[i] >= 0) {
                Found++;
            }
        }
        auto Finish = chrono::steady_clock::now();
        SearchTime += chrono::duration<double>(Finish - Start).count();

        WriteBlock(FileOut, Block, Res.data(), Count);
    }
    fclose(FileIn);
    fclose(FileOut);

    return Found;
}

void TestTask2(const vector<string>& Keys, double& TimeSeq, double& TimeSeqSearch) {
    vector<string> ExampleKeys;
    LoadKeys("example_keys.txt", ExampleKeys);
    SearchSequential(ExampleKeys, "example_find.txt", "example_result.txt");

    FILE* File = NULL;
    fopen_s(&File, "example_result.txt", "r");
    char Line[LINE_LEN * 2];
    cout << "example_result.txt:\n";

    while (fgets(Line, sizeof(Line), File)) {
        cout << "   " << Line;
    }
    fclose(File);

    int Found = 0;
    TimeSeqSearch = 1.0e9;
    TimeSeq = GetMinTime([&] {
        Found = SearchSequential(Keys, "find.txt", "result_seq.txt");
        if (TimeSeqSearch > SearchTime) {
            TimeSeqSearch = SearchTime;
        }
        });

    cout << "\nsequential:  found = " << Found
        << "   total = " << TimeSeq * 1000 << " ms"
        << "   search = " << TimeSeqSearch * 1000 << " ms\n";
}



// Task 3 -=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=
struct ThreadData {
    const vector<string>* Keys;
    const vector<string>* Block;
    int* Res;
    int Count;
};

volatile LONG NextIndex = 0;
volatile LONG FoundCount = 0;
CRITICAL_SECTION CriticalSection;

// "Параллелизм150903_u.pdf", p. 150, 279
// https://learn.microsoft.com/en-us/windows/win32/api/winnt/nf-winnt-interlockedexchangeadd
DWORD WINAPI SearchThreadInterlocked(LPVOID Param) {
    ThreadData* Data = (ThreadData*)Param;
    int LocalFound = 0;
    while (true) {
        int Begin = InterlockedExchangeAdd(&NextIndex, CHUNK);
        if (Begin >= Data->Count) {
            break;
        }
        int End = min(Begin + CHUNK, Data->Count);

        for (int i = Begin; i < End; i++) {
            Data->Res[i] = BinarySearch(*Data->Keys, (*Data->Block)[i]);
            if (Data->Res[i] >= 0) {
                LocalFound++;
            }
        }
    }
    InterlockedExchangeAdd(&FoundCount, LocalFound);
    return 0;
}

// "Параллелизм150903_u.pdf", p. 150, 279, 291
// https://learn.microsoft.com/en-us/windows/win32/sync/using-critical-section-objects
DWORD WINAPI SearchThreadCritical(LPVOID Param) {
    ThreadData* Data = (ThreadData*)Param;
    while (true) {
        EnterCriticalSection(&CriticalSection);
        int Begin = NextIndex;
        NextIndex += CHUNK;
        LeaveCriticalSection(&CriticalSection);

        if (Begin >= Data->Count) {
            break;
        }
        int End = min(Begin + CHUNK, Data->Count);

        int LocalFound = 0;
        for (int i = Begin; i < End; i++) {
            Data->Res[i] = BinarySearch(*Data->Keys, (*Data->Block)[i]);

            if (Data->Res[i] >= 0) {
                LocalFound++;
            }
        }

        EnterCriticalSection(&CriticalSection);
        FoundCount += LocalFound;
        LeaveCriticalSection(&CriticalSection);
    }

    return 0;
}

// "Параллелизм150903_u.pdf", p. 151, 247-249
int SearchWinThreads(const vector<string>& Keys, const char* FindName, const char* OutName,
    int Threads, LPTHREAD_START_ROUTINE ThreadFun) {

    FILE* FileIn = NULL;
    fopen_s(&FileIn, FindName, "r");
    FILE* FileOut = NULL;
    fopen_s(&FileOut, OutName, "w");
    vector<string> Block(BLOCK_SIZE);
    vector<int> Res(BLOCK_SIZE);
    vector<HANDLE> hThread(Threads);
    FoundCount = 0;
    SearchTime = 0;

    int Count;
    while ((Count = ReadBlock(FileIn, Block)) > 0) {
        auto Start = chrono::steady_clock::now();
        ThreadData Data = { &Keys, &Block, Res.data(), Count };
        NextIndex = 0;

        for (int i = 0; i < Threads - 1; i++) {
            hThread[i] = CreateThread(0, 0, ThreadFun, &Data, 0, 0);
        }
        ThreadFun(&Data);

        if (Threads > 1) {
            WaitForMultipleObjects(Threads - 1, hThread.data(), true, INFINITE);
        }

        for (int i = 0; i < Threads - 1; i++) {
            CloseHandle(hThread[i]);
        }
        auto Finish = chrono::steady_clock::now();
        SearchTime += chrono::duration<double>(Finish - Start).count();

        WriteBlock(FileOut, Block, Res.data(), Count);
    }

    fclose(FileIn);
    fclose(FileOut);

    return FoundCount;
}

// "Параллелизм150903_u.pdf", p. 46-47
void PrintParallel(const char* Name, int Threads, int Found, double Time, double TimeSearch,
    double TimeSeq, double TimeSeqSearch, bool Same) {

    double Sp = TimeSeq / Time;
    double SpSearch = TimeSeqSearch / TimeSearch;
    cout << Name << " p = " << Threads
        << "   found = " << Found
        << "   total = " << Time * 1000 << " ms"
        << "   search = " << TimeSearch * 1000 << " ms"
        << "   Sp = " << Sp
        << "   Sp(search) = " << SpSearch
        << "   Ep(search) = " << SpSearch / Threads
        << "   " << (Same ? "OK" : "MISMATCH") << endl;
}

void TestTask3(const vector<string>& Keys, double TimeSeq, double TimeSeqSearch) {
    // "Параллелизм150903_u.pdf", p. 159
    // https://learn.microsoft.com/en-us/windows/win32/api/sysinfoapi/nf-sysinfoapi-getsysteminfo
    SYSTEM_INFO si;
    GetSystemInfo(&si);
    int Cores = (int)si.dwNumberOfProcessors;
    cout << "number of processors: " << Cores << "\n\n";

    vector<int> ThreadsList;
    for (int Threads = 1; Threads < Cores; Threads *= 2) {
        ThreadsList.push_back(Threads);
    }
    ThreadsList.push_back(Cores);

    InitializeCriticalSection(&CriticalSection);

    const char* Names[2] = { "Interlocked:     ", "CriticalSection: " };
    LPTHREAD_START_ROUTINE Functions[2] = { SearchThreadInterlocked, SearchThreadCritical };

    for (int v = 0; v < 2; v++) {
        for (size_t k = 0; k < ThreadsList.size(); k++) {
            int Threads = ThreadsList[k];
            int Found = 0;
            double TimeSearch = 1.0e9;
            double Time = GetMinTime([&] {
                Found = SearchWinThreads(Keys, "find.txt", "result_win.txt", Threads, Functions[v]);
                if (TimeSearch > SearchTime) {
                    TimeSearch = SearchTime;
                }
                });

            bool Same = CompareFiles("result_seq.txt", "result_win.txt");
            PrintParallel(Names[v], Threads, Found, Time, TimeSearch, TimeSeq, TimeSeqSearch, Same);
        }
        cout << endl;
    }

    DeleteCriticalSection(&CriticalSection);
}



int main()
{
    srand((unsigned int)time(NULL));
    cout << fixed << setprecision(4);
    const char* separator = "-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=-=";

    const int n = 1000000;
    const int m = 2000000;

    cout << "Task 1 " << separator << endl;
    TestTask1(n, m);

    vector<string> Keys;
    double TimeLoad = GetMinTime([&] { LoadKeys("keys.txt", Keys); }, 1);
    cout << "load keys.txt: " << TimeLoad * 1000 << " ms\n";

    double TimeSeq = 0, TimeSeqSearch = 0;
    cout << "\nTask 2 " << separator << endl;
    TestTask2(Keys, TimeSeq, TimeSeqSearch);

    cout << "\nTask 3 " << separator << endl;
    TestTask3(Keys, TimeSeq, TimeSeqSearch);

    cout << endl;
    system("pause");

    return 0;
}
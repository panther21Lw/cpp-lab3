// lab3.cpp : Defines the entry point for the application.
//

#include "framework.h"
#include "lab3-star.h"

#include <queue>
#include <string>
#include <thread>
#include <mutex>
#include <condition_variable>
#include <algorithm>
#include <random>
#include <chrono>

std::queue<std::string> buffer;
std::mutex mtx;
std::condition_variable cv;
bool finished = false;
bool stoppedByEsc = false;
bool new_data = false;

HANDLE hProducerThread, hConsumerThread;
DWORD dwProducerID, dwConsumerID;

HWND hWndGlobal;
RECT rectTop, rectBottom;
std::string currentOut;
std::string sortedOutGlobal;

int extraThreadsCount = 0;

std::vector<HANDLE> workerThreads;

HANDLE hStartEvent = NULL;
HANDLE hCopyMutex = NULL;

std::vector<int> masterArray(10'000'000);

std::vector<HANDLE> stopEvents;

void PrepareMasterData()
{
    std::mt19937 rng(123);
    std::uniform_int_distribution<int> dist(0, 1'000'000);
    for (auto& x : masterArray) x = dist(rng);
}

// функція для кожного потоку, яка сортує великий масив та міряє час виконання операції
DWORD WINAPI WorkerThread(LPVOID lpParam)
{
    size_t idx = (size_t)lpParam;
    DWORD tid = GetCurrentThreadId();
    printf("[T%lu] created; waiting for signal to start\n", tid);

    HANDLE waits[2] = { hStartEvent, stopEvents[idx] };
    DWORD wr = WaitForMultipleObjects(2, waits, FALSE, INFINITE);

    if (wr == WAIT_OBJECT_0 + 1)
    {
        printf("T%lu stop requested before start --> exit\n", tid);
        ExitThread(0);
    }

    printf("[T%lu] started\n", tid);
    DWORD mr = WaitForSingleObject(hCopyMutex, INFINITE);
    if (mr == WAIT_OBJECT_0)
    {
        printf("[T%lu] lock --> copying shared array\n", tid);
        std::vector<int> local(masterArray);
        ReleaseMutex(hCopyMutex);
        printf("[T%lu] unlock\n", tid);


        auto t0 = std::chrono::high_resolution_clock::now();
        std::sort(local.begin(), local.end());
        auto t1 = std::chrono::high_resolution_clock::now();
        auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(t1 - t0).count();
        printf("[T%lu] sorted local copy of shared array in %lld ms\n", tid, (long long)ms);
    }
    else {
        printf("[T%lu] failed to acquire mutex\n", tid);
    }

    printf("[T%lu] exiting\n", tid);
    ExitThread(0);
    return 0;

}

DWORD WINAPI ProducerThread(LPVOID)
{
    std::string input;
    while (!finished)
    {
        for (int key = 8; key <= 222; ++key)
        {
            if (GetAsyncKeyState(key) & 0x0001)
            {
                if (key == VK_ESCAPE)
                {
                    std::lock_guard<std::mutex> lock(mtx);
                    finished = true;
                    stoppedByEsc = true;
                    cv.notify_all();
                    InvalidateRect(hWndGlobal, NULL, TRUE);
                    return 0;
                }
                else if (key == VK_RETURN)
                {
                    {
                        std::lock_guard<std::mutex> lock(mtx);
                        if (!input.empty())
                        {
                            buffer.push(input);
                            new_data = true;
                        }
                    }
                    cv.notify_one();
                    input.clear();
                }
                else
                {
                    char ch = MapVirtualKey(key, MAPVK_VK_TO_CHAR);
                    if (ch >= 32 && ch <= 126)
                    {
                        input += ch;
                        currentOut = input;
                        InvalidateRect(hWndGlobal, NULL, TRUE);
                    }
                }
            }
        }
        Sleep(20);
    }
    return 0;
}

DWORD WINAPI ConsumerThread(LPVOID)
{
    while (true)
    {
        std::unique_lock<std::mutex> lock(mtx);
        cv.wait(lock, [] { return new_data || finished;  });

        if (finished && buffer.empty())
        {
            break;
        }

        if (!buffer.empty())
        {
            std::string data = buffer.front();
            buffer.pop();
            lock.unlock();

            std::sort(data.begin(), data.end());
            sortedOutGlobal = data;

            InvalidateRect(hWndGlobal, NULL, TRUE);
        }
        new_data = false;
    }
    return 0;
}


#define MAX_LOADSTRING 100

// Global Variables:
HINSTANCE hInst;                                // current instance
WCHAR szTitle[MAX_LOADSTRING];                  // The title bar text
WCHAR szWindowClass[MAX_LOADSTRING];            // the main window class name

// Forward declarations of functions included in this code module:
ATOM                MyRegisterClass(HINSTANCE hInstance);
BOOL                InitInstance(HINSTANCE, int);
LRESULT CALLBACK    WndProc(HWND, UINT, WPARAM, LPARAM);
INT_PTR CALLBACK    About(HWND, UINT, WPARAM, LPARAM);

int APIENTRY wWinMain(_In_ HINSTANCE hInstance,
    _In_opt_ HINSTANCE hPrevInstance,
    _In_ LPWSTR    lpCmdLine,
    _In_ int       nCmdShow)
{
    UNREFERENCED_PARAMETER(hPrevInstance);
    UNREFERENCED_PARAMETER(lpCmdLine);

    // TODO: Place code here.

    // Initialize global strings
    LoadStringW(hInstance, IDS_APP_TITLE, szTitle, MAX_LOADSTRING);
    LoadStringW(hInstance, IDC_LAB3STAR, szWindowClass, MAX_LOADSTRING);
    MyRegisterClass(hInstance);

    // Perform application initialization:
    if (!InitInstance(hInstance, nCmdShow))
    {
        return FALSE;
    }

    HACCEL hAccelTable = LoadAccelerators(hInstance, MAKEINTRESOURCE(IDC_LAB3STAR));

    MSG msg;

    // Main message loop:
    while (GetMessage(&msg, nullptr, 0, 0))
    {
        if (!TranslateAccelerator(msg.hwnd, hAccelTable, &msg))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);
        }
    }

    return (int)msg.wParam;
}

//
//  FUNCTION: MyRegisterClass()
//
//  PURPOSE: Registers the window class.
//
ATOM MyRegisterClass(HINSTANCE hInstance)
{
    WNDCLASSEXW wcex;

    wcex.cbSize = sizeof(WNDCLASSEX);

    wcex.style = CS_HREDRAW | CS_VREDRAW;
    wcex.lpfnWndProc = WndProc;
    wcex.cbClsExtra = 0;
    wcex.cbWndExtra = 0;
    wcex.hInstance = hInstance;
    wcex.hIcon = LoadIcon(hInstance, MAKEINTRESOURCE(IDI_LAB3STAR));
    wcex.hCursor = LoadCursor(nullptr, IDC_ARROW);
    wcex.hbrBackground = (HBRUSH)(COLOR_WINDOW + 1);
    wcex.lpszMenuName = MAKEINTRESOURCEW(IDC_LAB3STAR);
    wcex.lpszClassName = szWindowClass;
    wcex.hIconSm = LoadIcon(wcex.hInstance, MAKEINTRESOURCE(IDI_SMALL));

    return RegisterClassExW(&wcex);
}

//
//   FUNCTION: InitInstance(HINSTANCE, int)
//
//   PURPOSE: Saves instance handle and creates main window
//
//   COMMENTS:
//
//        In this function, we save the instance handle in a global variable and
//        create and display the main program window.
//
BOOL InitInstance(HINSTANCE hInstance, int nCmdShow)
{
    hInst = hInstance; // Store instance handle in our global variable

    HWND hWnd = CreateWindowW(szWindowClass, szTitle, WS_OVERLAPPEDWINDOW,
        CW_USEDEFAULT, CW_DEFAULT, 450, 300, nullptr, nullptr, hInstance, nullptr);

    if (!hWnd)
    {
        return FALSE;
    }

    ShowWindow(hWnd, nCmdShow);
    UpdateWindow(hWnd);

    return TRUE;
}

//
//  FUNCTION: WndProc(HWND, UINT, WPARAM, LPARAM)
//
//  PURPOSE: Processes messages for the main window.
//
//  WM_COMMAND  - process the application menu
//  WM_PAINT    - Paint the main window
//  WM_DESTROY  - post a quit message and return
//
//
LRESULT CALLBACK WndProc(HWND hWnd, UINT message, WPARAM wParam, LPARAM lParam)
{
    switch (message)
    {
    case WM_COMMAND:
    {
        int wmId = LOWORD(wParam);
        // Parse the menu selections:
        switch (wmId)
        {
        case IDM_ABOUT:
            DialogBox(hInst, MAKEINTRESOURCE(IDD_ABOUTBOX), hWnd, About);
            break;
        case IDM_EXIT:
            DestroyWindow(hWnd);
            break;

        case ID_THREADS_ADDTHREAD:
            // створити потік за допомогою createThread()
            // покласти його хендлер у відповідний масив
        {
            HANDLE hStop = CreateEvent(NULL, FALSE, FALSE, NULL);
            stopEvents.push_back(hStop);

            size_t idx = stopEvents.size() - 1;

            HANDLE h = CreateThread(NULL, 0, WorkerThread, (LPVOID)idx, 0, NULL);
            if (h)
            {
                workerThreads.push_back(h);
                extraThreadsCount = (int)workerThreads.size();
                printf("[MAIN] worker added, total=%d\n", extraThreadsCount);
            }
            else {
                printf("[MAIN] failed to create worker thread\n");
            }

            InvalidateRect(hWndGlobal, NULL, TRUE);
        }
            break;

        case ID_THREADS_STOPTHREAD:
        {
            if (extraThreadsCount > 0 && !workerThreads.empty())
            {
                // зупинити потік, хендлер якого крайній у масиві хендлерів
                // звільнити хендлер
                // видалити хендлер з масиву

                size_t idx = workerThreads.size() - 1;

                if (stopEvents[idx]) SetEvent(stopEvents[idx]);

                WaitForSingleObject(workerThreads[idx], 2000);

                CloseHandle(workerThreads[idx]);
                workerThreads.pop_back();

                CloseHandle(stopEvents[idx]);
                stopEvents.pop_back();

                extraThreadsCount = (int)workerThreads.size();
                printf("[MAIN] worker removed, total=%d\n", extraThreadsCount);
            }

            InvalidateRect(hWndGlobal, NULL, TRUE);
        }
            break;

        case ID_THREADS_STARTTHREADS:
            // запускаємо всі створені потоки за допомогою івента
        {
            PrepareMasterData();

            ResetEvent(hStartEvent);
            SetEvent(hStartEvent);

            printf("[MAIN] start signal sent to %zu threads\n", workerThreads.size());

            extraThreadsCount = (int)workerThreads.size();
            ResetEvent(hStartEvent);
            InvalidateRect(hWndGlobal, NULL, TRUE);
        }
            break;
        default:
            return DefWindowProc(hWnd, message, wParam, lParam);
        }
    }
    break;

    case WM_CREATE:
    {
        // Консоль для журналювання 
        AllocConsole();
        FILE* fp;
        freopen_s(&fp, "CONOUT$", "w", stdout);
        printf("[MAIN THREAD] console allocated, tid=%lu\n", GetCurrentThreadId());

        hCopyMutex = CreateMutex(NULL, FALSE, NULL);
        hStartEvent = CreateEvent(NULL, TRUE, FALSE, NULL); // manual reset event


        hWndGlobal = hWnd;
        GetClientRect(hWnd, &rectTop);
        rectBottom = rectTop;
        rectTop.bottom = rectTop.bottom / 2;
        rectBottom.top = rectTop.bottom;

        hProducerThread = CreateThread(NULL, 0, ProducerThread, NULL, 0, &dwProducerID);
        hConsumerThread = CreateThread(NULL, 0, ConsumerThread, NULL, 0, &dwConsumerID);
    }
    break;

    case WM_PAINT:
    {
        PAINTSTRUCT ps;
        HDC hdc = BeginPaint(hWnd, &ps);

        SetBkColor(hdc, RGB(120, 150, 120));

        if (!stoppedByEsc)
        {
            std::wstring winput(currentOut.begin(), currentOut.end());
            DrawText(hdc, winput.c_str(), -1, &rectTop, DT_CENTER | DT_VCENTER | DT_SINGLELINE);

            std::wstring wsorted(sortedOutGlobal.begin(), sortedOutGlobal.end());
            DrawText(hdc, wsorted.c_str(), -1, &rectBottom, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }
        else
        {
            SetBkColor(hdc, RGB(180, 120, 120));
            DrawText(hdc, L"Finished by ESC", -1, &rectTop, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
            DrawText(hdc, L"Finished by ESC", -1, &rectBottom, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
        }

        RECT clientRect;
        GetClientRect(hWnd, &clientRect);
        int midY = (clientRect.bottom - clientRect.top) / 2;


        HPEN hPen = CreatePen(PS_DOT, 1, RGB(0, 255, 0));
        HGDIOBJ oldPen = SelectObject(hdc, hPen);

        MoveToEx(hdc, rectTop.left, midY, NULL);
        LineTo(hdc, rectTop.right, midY);

        SelectObject(hdc, oldPen);
        DeleteObject(hPen);

        SetBkColor(hdc, RGB(0, 230, 0));
        RECT labelTop = rectTop;
        labelTop.bottom = labelTop.top + 20;
        DrawText(hdc, L"Producer thread: inputs data", -1, &labelTop, DT_LEFT | DT_TOP | DT_SINGLELINE);

        RECT labelBottom = rectBottom;
        labelBottom.bottom = labelBottom.top + 20;
        DrawText(hdc, L"Consumer thread: prints sorted data", -1, &labelBottom, DT_LEFT | DT_TOP | DT_SINGLELINE);

        std::wstring info = L"Extra threads: " + std::to_wstring(extraThreadsCount);
        DrawText(hdc, info.c_str(), -1, &clientRect, DT_RIGHT | DT_TOP | DT_SINGLELINE);

        // TODO: Add any drawing code that uses hdc here...
        EndPaint(hWnd, &ps);
    }
    break;
    case WM_SIZE:
    {
        GetClientRect(hWnd, &rectTop);
        rectBottom = rectTop;
        rectTop.bottom = rectTop.bottom / 2;
        rectBottom.top = rectTop.bottom;
        InvalidateRect(hWnd, NULL, TRUE);
    }
    break;
    case WM_DESTROY:
    {
        {
            std::lock_guard<std::mutex> lock(mtx);
            finished = true;
            cv.notify_all();
        }
        Sleep(100);
        WaitForSingleObject(hProducerThread, 1000);
        WaitForSingleObject(hConsumerThread, 1000);
        CloseHandle(hProducerThread);
        CloseHandle(hConsumerThread);
   
        
        for (size_t i = 0; i < stopEvents.size(); ++i)
        {
            if (stopEvents[i]) SetEvent(stopEvents[i]);
        }
        if (!workerThreads.empty())
        {
            WaitForMultipleObjects((DWORD)workerThreads.size(), workerThreads.data(), TRUE, 5000);
        }
        for (HANDLE h : workerThreads) CloseHandle(h);
        workerThreads.clear();
        for (HANDLE e : stopEvents) CloseHandle(e);
        stopEvents.clear();

        if (hCopyMutex) CloseHandle(hCopyMutex);
        if (hStartEvent) CloseHandle(hStartEvent);

        PostQuitMessage(0);
    }
    break;
    default:
        return DefWindowProc(hWnd, message, wParam, lParam);
    }
    return 0;
}

// Message handler for about box.
INT_PTR CALLBACK About(HWND hDlg, UINT message, WPARAM wParam, LPARAM lParam)
{
    UNREFERENCED_PARAMETER(lParam);
    switch (message)
    {
    case WM_INITDIALOG:
        return (INT_PTR)TRUE;

    case WM_COMMAND:
        if (LOWORD(wParam) == IDOK || LOWORD(wParam) == IDCANCEL)
        {
            EndDialog(hDlg, LOWORD(wParam));
            return (INT_PTR)TRUE;
        }
        break;
    }
    return (INT_PTR)FALSE;
}

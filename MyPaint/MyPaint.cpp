#include "pch.h"
#include "MyPaint.h"
#include "MyPaintDlg.h"

#pragma comment(lib, "gdiplus.lib")

#ifdef _DEBUG
#define new DEBUG_NEW
#endif

BEGIN_MESSAGE_MAP(CMyPaintApp, CWinApp)
END_MESSAGE_MAP()

CMyPaintApp theApp;

CMyPaintApp::CMyPaintApp()
{
}

BOOL CMyPaintApp::InitInstance()
{
    INITCOMMONCONTROLSEX icc{};
    icc.dwSize = sizeof(icc);
    icc.dwICC = ICC_WIN95_CLASSES;
    InitCommonControlsEx(&icc);

    CWinApp::InitInstance();

    Gdiplus::GdiplusStartupInput options;
    ULONG_PTR token = 0;
    if (Gdiplus::GdiplusStartup(&token, &options, nullptr) != Gdiplus::Ok)
    {
        AfxMessageBox(L"이미지 처리 기능을 시작할 수 없습니다.", MB_ICONERROR);
        return FALSE;
    }
    // 대화 상자가 보유한 비트맵을 GDI+ 종료 전에 해제한다.
    {
        CMyPaintDlg dlg;
        m_pMainWnd = &dlg;
        dlg.DoModal();
        m_pMainWnd = nullptr;
    }
    Gdiplus::GdiplusShutdown(token);

    return FALSE;
}

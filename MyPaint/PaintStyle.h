#pragma once

#include <afxwin.h>
#include <afxcmn.h>

namespace PaintStyle
{
    constexpr COLORREF Surface = RGB(255, 255, 255);
    constexpr COLORREF Background = RGB(243, 244, 246);
    constexpr COLORREF Workspace = RGB(229, 231, 235);
    constexpr COLORREF Divider = RGB(209, 213, 219);
    constexpr COLORREF Text = RGB(31, 41, 55);
    constexpr COLORREF Muted = RGB(86, 99, 119);
    constexpr COLORREF Accent = RGB(37, 99, 235);
    constexpr COLORREF AccentDark = RGB(29, 78, 216);
    constexpr COLORREF Selection = RGB(219, 234, 254);
    constexpr COLORREF Pass = RGB(21, 128, 61);
    constexpr COLORREF Fail = RGB(220, 38, 38);

    // 팔레트 버튼과 실제 펜이 같은 색상표를 사용한다.
    constexpr COLORREF Palette[] = {
        RGB(25, 32, 43), RGB(124, 138, 158), RGB(255, 255, 255),
        RGB(220, 58, 73), RGB(244, 132, 42), RGB(248, 201, 50),
        RGB(18, 165, 111), RGB(35, 108, 218), RGB(130, 79, 205)
    };

    inline int Pixels(HWND window, int logical)
    {
        return MulDiv(logical, ::GetDpiForWindow(window), USER_DEFAULT_SCREEN_DPI);
    }
}

// 배치, 캡션, 탭 순서와 체크 동작은 리소스의 표준 컨트롤에서 관리한다.
class CThemedDialog : public CDialog
{
protected:
    CThemedDialog() = default;
    explicit CThemedDialog(UINT resource, CWnd* parent) : CDialog(resource, parent) {}
    BOOL OnInitDialog() override;
    void SetColorSample(COLORREF color);
    bool HighContrast() const { return m_highContrast; }

    afx_msg HBRUSH OnCtlColor(CDC* dc, CWnd* control, UINT type);
    afx_msg void OnDrawItem(int id, LPDRAWITEMSTRUCT item);
    afx_msg void OnDrawButton(UINT id, NMHDR* header, LRESULT* result);
    DECLARE_MESSAGE_MAP()

private:
    void DrawCaption(CDC& dc, const CRect& area, CWnd& button, COLORREF color, bool checked);
    CFont m_title, m_section, m_bold, m_icons;
    COLORREF m_sample = CLR_INVALID;
    bool m_highContrast = false;
};

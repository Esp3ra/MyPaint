#include "pch.h"
#include "Resource.h"
#include "PaintStyle.h"
#include <gdiplus.h>
#include <algorithm>

using namespace PaintStyle;

namespace
{
    static_assert(_countof(Palette) == IDC_INK_PURPLE - IDC_INK_BLACK + 1, "Palette size");

    // Windows 기본 글꼴 Segoe MDL2 Assets. 해당 글리프가 없으면 캡션만 표시한다.
    wchar_t Icon(int id)
    {
        switch (id)
        {
        case IDC_NEW_IMAGE: return 0xE7C3; // Page
        case IDC_OPEN_IMAGE: return 0xE8E5; // OpenFile
        case IDC_SAVE_IMAGE: case IDC_EXPORT_MEASURES: return 0xE74E; // Save
        case IDC_UNDO: return 0xE7A7;
        case IDC_REDO: return 0xE7A6;
        case IDC_PEN: return 0xE70F;
        case IDC_ERASER: return 0xE75C;
        case IDC_CUSTOM_COLOR: return 0xE790;
        case IDC_FIT: return 0xE9A6;
        case IDC_DELETE_RESULT: return 0xE74D;
        case IDC_PICK_REFERENCE: return 0xE8B0;
        default: return 0;
        }
    }

    void RoundedBox(CDC& dc, CRect area, int radius, COLORREF fill, COLORREF edge)
    {
        const int diameter = (std::min)({ radius * 2, area.Width() - 1, area.Height() - 1 });
        if (diameter < 1) return;
        Gdiplus::Graphics g(dc.GetSafeHdc());
        g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
        Gdiplus::GraphicsPath path;
        const int x = area.left, y = area.top;
        const int right = area.right - diameter - 1, bottom = area.bottom - diameter - 1;
        path.AddArc(x, y, diameter, diameter, 180, 90);
        path.AddArc(right, y, diameter, diameter, 270, 90);
        path.AddArc(right, bottom, diameter, diameter, 0, 90);
        path.AddArc(x, bottom, diameter, diameter, 90, 90);
        path.CloseFigure();
        Gdiplus::SolidBrush brush(Gdiplus::Color(GetRValue(fill), GetGValue(fill), GetBValue(fill)));
        Gdiplus::Pen pen(Gdiplus::Color(GetRValue(edge), GetGValue(edge), GetBValue(edge)));
        g.FillPath(&brush, &path);
        g.DrawPath(&pen, &path);
    }

    void Swatch(CDC& dc, const CRect& area, COLORREF color, bool checked, bool hot)
    {
        const int side = (std::min)(area.Width(), area.Height()) - 2;
        const CPoint center = area.CenterPoint();
        CRect box(CPoint(center.x - side / 2, center.y - side / 2), CSize(side, side));
        if (checked || hot)
        {
            const COLORREF ring = checked ? Accent : Divider;
            RoundedBox(dc, box, side / 2, ring, ring);
            CRect gap(box);
            gap.DeflateRect(side / 12, side / 12);
            RoundedBox(dc, gap, side / 2, Surface, Surface);
        }
        const int inset = (std::max)(1, side / 7);
        box.DeflateRect(inset, inset);
        RoundedBox(dc, box, side / 2, color, color == Surface ? Divider : color);
    }

    COLORREF LabelColor(int id)
    {
        switch (id)
        {
        case IDC_STATUS_TOOL: case IDC_WIDTH_VALUE:
        case IDC_STEP_REFERENCE: case IDC_STEP_CONDITION: case IDC_STEP_RESULTS:
            return AccentDark;
        case IDC_PASS_COUNT: return Pass;
        case IDC_FAIL_COUNT: return Fail;
        case IDC_STATUS: case IDC_SCALE_INFO: case IDC_RESULT_SUMMARY:
        case IDC_DRAW_LABEL: case IDC_PALETTE_LABEL: case IDC_COLOR_LABEL: case IDC_WIDTH_LABEL:
            return Muted;
        default: return Text;
        }
    }
}

BEGIN_MESSAGE_MAP(CThemedDialog, CDialog)
    ON_WM_CTLCOLOR()
    ON_WM_DRAWITEM()
    ON_NOTIFY_RANGE(NM_CUSTOMDRAW, IDC_NEW_IMAGE, IDC_INK_PURPLE, &CThemedDialog::OnDrawButton)
    ON_NOTIFY_RANGE(NM_CUSTOMDRAW, IDC_PICK_REFERENCE, IDC_START_MEASURE, &CThemedDialog::OnDrawButton)
    ON_NOTIFY_RANGE(NM_CUSTOMDRAW, IDC_DELETE_RESULT, IDC_EXPORT_MEASURES, &CThemedDialog::OnDrawButton)
END_MESSAGE_MAP()

BOOL CThemedDialog::OnInitDialog()
{
    const BOOL focus = CDialog::OnInitDialog();
    HIGHCONTRAST contrast{ sizeof(contrast) };
    m_highContrast = ::SystemParametersInfo(SPI_GETHIGHCONTRAST, sizeof(contrast), &contrast, 0)
        && (contrast.dwFlags & HCF_HIGHCONTRASTON) != 0;
    LOGFONT font{};
    if (!GetFont() || !GetFont()->GetLogFont(&font)) return focus;
    const UINT dpi = ::GetDpiForWindow(m_hWnd);
    font.lfWeight = FW_BOLD;
    m_bold.CreateFontIndirect(&font);
    font.lfHeight = -MulDiv(10, dpi, 72);
    m_section.CreateFontIndirect(&font);
    font.lfHeight = -MulDiv(12, dpi, 72);
    m_title.CreateFontIndirect(&font);
    LOGFONT symbols{};
    symbols.lfHeight = -MulDiv(11, dpi, 72);
    symbols.lfCharSet = DEFAULT_CHARSET;
    wcscpy_s(symbols.lfFaceName, L"Segoe MDL2 Assets");
    m_icons.CreateFontIndirect(&symbols);
    for (CWnd* child = GetWindow(GW_CHILD); child; child = child->GetNextWindow())
    {
        CFont* style = nullptr;
        switch (child->GetDlgCtrlID())
        {
        case IDC_MEASURE_TITLE: style = &m_title; break;
        case IDC_REFERENCE_TITLE: case IDC_CONDITION_TITLE: case IDC_RESULTS_TITLE:
        case IDC_ZOOM_IN: case IDC_ZOOM_OUT: style = &m_section; break;
        case IDC_STEP_REFERENCE: case IDC_STEP_CONDITION: case IDC_STEP_RESULTS:
        case IDC_DRAW_LABEL: case IDC_COLOR_LABEL: case IDC_PALETTE_LABEL: case IDC_WIDTH_LABEL:
        case IDC_PASS_COUNT: case IDC_FAIL_COUNT: case IDC_WIDTH_VALUE: case IDC_STATUS_TOOL:
        case IDC_ZOOM_VALUE: style = &m_bold; break;
        }
        if (style && style->GetSafeHandle()) child->SetFont(style, FALSE);
    }
    return focus;
}

HBRUSH CThemedDialog::OnCtlColor(CDC* dc, CWnd* control, UINT type)
{
    HBRUSH base = CDialog::OnCtlColor(dc, control, type);
    if (m_highContrast) return base;
    if (type == CTLCOLOR_DLG || type == CTLCOLOR_BTN || type == CTLCOLOR_STATIC || type == CTLCOLOR_EDIT)
    {
        const bool enabled = control->IsWindowEnabled() != FALSE;
        dc->SetTextColor(enabled ? LabelColor(control->GetDlgCtrlID()) : Muted);
        const COLORREF background = !enabled ? Workspace : type == CTLCOLOR_EDIT ? Background : Surface;
        dc->SetBkColor(background);
        dc->SetDCBrushColor(background);
        return static_cast<HBRUSH>(::GetStockObject(DC_BRUSH));
    }
    return base;
}

void CThemedDialog::SetColorSample(COLORREF color)
{
    if (m_sample == color) return;
    m_sample = color;
    CString hex;
    hex.Format(L"#%02X%02X%02X", GetRValue(color), GetGValue(color), GetBValue(color));
    SetDlgItemText(IDC_COLOR_VALUE, hex);
    GetDlgItem(IDC_COLOR_SAMPLE)->Invalidate(FALSE);
}

void CThemedDialog::OnDrawItem(int id, LPDRAWITEMSTRUCT item)
{
    if (item->CtlType != ODT_STATIC)
    {
        CDialog::OnDrawItem(id, item);
        return;
    }
    CDC& dc = *CDC::FromHandle(item->hDC);
    CRect rect(item->rcItem);
    dc.FillSolidRect(rect, m_highContrast ? ::GetSysColor(COLOR_BTNFACE) : Surface);
    if (id == IDC_COLOR_SAMPLE)
    {
        RoundedBox(dc, rect, Pixels(m_hWnd, 4), m_sample, Divider);
        return;
    }
    if (rect.Width() > rect.Height()) rect.bottom = rect.top + 1;
    else rect.right = rect.left + 1;
    dc.FillSolidRect(rect, m_highContrast ? ::GetSysColor(COLOR_BTNTEXT) : Divider);
}

void CThemedDialog::DrawCaption(CDC& dc, const CRect& area, CWnd& button, COLORREF color, bool checked)
{
    CString caption;
    button.GetWindowText(caption);
    CRect label(area);
    CFont* font = checked && m_bold.GetSafeHandle() ? &m_bold : button.GetFont();
    dc.SetTextColor(color);
    dc.SetBkMode(TRANSPARENT);
    if (font) dc.SelectObject(font);
    const int width = dc.GetTextExtent(caption).cx;
    const wchar_t glyph = button.GetDlgCtrlID() == IDC_START_MEASURE && checked
        ? L'\xE73E' : Icon(button.GetDlgCtrlID());
    if (glyph && m_icons.GetSafeHandle())
    {
        CFont* old = dc.SelectObject(&m_icons);
        WORD index = 0;
        const int iconWidth = dc.GetTextExtent(&glyph, 1).cx;
        const int gap = Pixels(m_hWnd, 6);
        const int left = (area.Width() - width - iconWidth - gap) / 2;
        if (left >= gap && ::GetGlyphIndices(dc.GetSafeHdc(), &glyph, 1, &index,
            GGI_MARK_NONEXISTING_GLYPHS) != GDI_ERROR && index != 0xFFFF)
        {
            CRect icon(area);
            icon.left += left;
            dc.DrawText(&glyph, 1, &icon, DT_SINGLELINE | DT_VCENTER | DT_LEFT | DT_NOPREFIX);
            label.left += iconWidth + gap;
        }
        dc.SelectObject(old);
    }
    UINT format = DT_SINGLELINE | DT_CENTER | DT_VCENTER | DT_END_ELLIPSIS;
    if (button.SendMessage(WM_QUERYUISTATE) & UISF_HIDEACCEL) format |= DT_HIDEPREFIX;
    dc.DrawText(caption, label, format);
}

void CThemedDialog::OnDrawButton(UINT id, NMHDR* header, LRESULT* result)
{
    *result = CDRF_DODEFAULT;
    auto* draw = reinterpret_cast<NMCUSTOMDRAW*>(header);
    if (m_highContrast || draw->dwDrawStage != CDDS_PREPAINT) return;

    CWnd& button = *CWnd::FromHandle(header->hwndFrom);
    // 기본 체크 상자와 입력란에는 Windows가 그리는 테마를 유지한다.
    const DWORD style = button.GetStyle();
    if (!(style & BS_PUSHLIKE) && (style & BS_TYPEMASK) != BS_PUSHBUTTON &&
        (style & BS_TYPEMASK) != BS_DEFPUSHBUTTON) return;
    CDC& dc = *CDC::FromHandle(draw->hdc);
    const int saved = dc.SaveDC();
    if (!saved) return;
    const CRect rect(draw->rc);
    const bool disabled = !button.IsWindowEnabled();
    const bool hot = (draw->uItemState & CDIS_HOT) != 0;
    const bool down = (draw->uItemState & CDIS_SELECTED) != 0;
    const bool checked = button.SendMessage(BM_GETCHECK) == BST_CHECKED;
    dc.FillSolidRect(rect, Surface);
    if (id >= IDC_INK_BLACK && id <= IDC_INK_PURPLE)
    {
        Swatch(dc, rect, Palette[id - IDC_INK_BLACK], checked, hot || down);
    }
    else
    {
        const bool primary = id == IDC_START_MEASURE;
        const bool flat = (id >= IDC_NEW_IMAGE && id <= IDC_REDO) || id == IDC_FIT || id == IDC_ACTUAL;
        COLORREF fill = Surface, edge = flat ? Surface : Divider, ink = Text;
        if (disabled)
        {
            fill = flat ? Surface : Background;
            ink = RGB(144, 154, 169);
        }
        else if (primary || checked)
        {
            fill = edge = (hot || down || (primary && checked)) ? AccentDark : Accent;
            ink = Surface;
        }
        else if (hot || down)
        {
            fill = down ? Selection : Background;
            edge = flat ? fill : Accent;
            ink = AccentDark;
        }
        else if (id == IDC_EXPORT_MEASURES)
        {
            fill = Selection;
            edge = ink = AccentDark;
        }
        if (id == IDC_RESET_MEASURES && !disabled) ink = Fail;
        if (fill != Surface || edge != Surface)
            RoundedBox(dc, rect, Pixels(m_hWnd, 5), fill, edge);
        DrawCaption(dc, rect, button, ink, checked);
    }
    if ((draw->uItemState & CDIS_FOCUS) && !(button.SendMessage(WM_QUERYUISTATE) & UISF_HIDEFOCUS))
    {
        CRect focus(rect);
        const int inset = Pixels(m_hWnd, 3);
        focus.DeflateRect(inset, inset);
        dc.DrawFocusRect(focus);
    }
    dc.RestoreDC(saved);
    *result = CDRF_SKIPDEFAULT;
}

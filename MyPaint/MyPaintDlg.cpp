#include "pch.h"
#include "MyPaint.h"
#include "MyPaintDlg.h"
#include <afxdlgs.h>
#include <afxlayout.h>
#include <algorithm>

namespace
{
    constexpr wchar_t Filters[] =
        L"PNG (*.png)|*.png|JPEG (*.jpg;*.jpeg)|*.jpg;*.jpeg|비트맵 (*.bmp)|*.bmp||";

    using PaintStyle::Palette;
}

BEGIN_MESSAGE_MAP(CMyPaintDlg, CThemedDialog)
    ON_WM_CLOSE()
    ON_WM_GETMINMAXINFO()
    ON_WM_HSCROLL()
    ON_MESSAGE(WM_PAINTCANVAS_CHANGED, &CMyPaintDlg::OnCanvasChanged)
    ON_MESSAGE(WM_MEASURE_CHANGED, &CMyPaintDlg::OnMeasureChanged)
    ON_MESSAGE(WM_MEASURE_EXPORT, &CMyPaintDlg::OnMeasureExport)
    ON_CONTROL_RANGE(BN_CLICKED, IDC_NEW_IMAGE, IDC_INK_PURPLE, &CMyPaintDlg::OnButton)
END_MESSAGE_MAP()

CMyPaintDlg::CMyPaintDlg(CWnd* parent) : CThemedDialog(IDD_MYPAINT_DIALOG, parent)
{
}

void CMyPaintDlg::DoDataExchange(CDataExchange* dx)
{
    CDialog::DoDataExchange(dx);
    DDX_Control(dx, IDC_CANVAS, m_canvas);
    DDX_Control(dx, IDC_WIDTH, m_width);
}

BOOL CMyPaintDlg::OnInitDialog()
{
    CThemedDialog::OnInitDialog();
    HICON icon = AfxGetApp()->LoadStandardIcon(IDI_APPLICATION);
    SetIcon(icon, TRUE);
    SetIcon(icon, FALSE);
    CheckDlgButton(IDC_MEASURE_PANEL, BST_CHECKED);
    m_width.SetRange(1, 50);
    m_width.SetPos(5);
    // 색상 견본에 올렸을 때 리소스의 원래 색상 이름도 확인할 수 있게 한다.
    if (m_paletteTip.Create(this, TTS_ALWAYSTIP | TTS_NOPREFIX))
    {
        for (int id = IDC_INK_BLACK; id <= IDC_INK_PURPLE; ++id)
        {
            CString& name = m_colorNames[id - IDC_INK_BLACK];
            GetDlgItemText(id, name);
            m_paletteTip.AddTool(GetDlgItem(id), name);
        }
        m_paletteTip.Activate(TRUE);
    }
    if (!m_canvas.Document().New())
    {
        AfxMessageBox(L"캔버스를 만들지 못했습니다.", MB_ICONERROR);
        EndDialog(IDCANCEL);
        return FALSE;
    }
    if (!m_panel.Initialize(this))
    {
        AfxMessageBox(L"측정 도구를 초기화하지 못했습니다.", MB_ICONERROR);
        EndDialog(IDCANCEL);
        return FALSE;
    }
    m_canvas.SetOverlay(&m_panel);
    if (GetDynamicLayout()) GetDynamicLayout()->SetMinSize(CSize(0, 0));
    // 최소 너비와 도구 위치는 리소스 편집기의 대화 상자를 기준으로 삼는다.
    CRect window, canvas, slider;
    GetWindowRect(&window);
    m_canvas.GetWindowRect(&canvas);
    m_width.GetWindowRect(&slider);
    m_minimum = window.Size();
    m_minimum.cx -= (std::max)(0, slider.Width() - 2 * slider.Height());
    m_minimum.cy -= canvas.Height() / 2;
    m_ready = true;
    MONITORINFO monitor{ sizeof(monitor) };
    if (::GetMonitorInfo(::MonitorFromWindow(m_hWnd, MONITOR_DEFAULTTONEAREST), &monitor))
    {
        const CRect work(monitor.rcWork);
        const int w = std::max<int>(m_minimum.cx, (std::min)(window.Width(), work.Width()));
        const int h = std::max<int>(m_minimum.cy, (std::min)(window.Height(), work.Height()));
        if (w < window.Width() || h < window.Height())
            MoveWindow(work.left + (work.Width() - w) / 2, work.top + (work.Height() - h) / 2, w, h);
    }
    ResizeDynamicLayout();
    m_panel.ShowWindow(SW_SHOWNA);
    UpdateTools();
    m_canvas.SetFocus();
    return FALSE;
}

void CMyPaintDlg::ResizeDynamicLayout()
{
    // 기본 배치와 창 크기 변경은 리소스의 동적 레이아웃 설정을 따른다.
    CDialog::ResizeDynamicLayout();
    if (!m_ready || IsIconic()) return;
    // 리소스 편집기의 자리 표시자와 자식 대화 상자를 맞춘다.
    CRect canvas, panel;
    GetDlgItem(IDC_MEASURE_AREA)->GetWindowRect(&panel);
    m_canvas.GetWindowRect(&canvas);
    int right = panel.right;
    if (IsDlgButtonChecked(IDC_MEASURE_PANEL) == BST_CHECKED)
    {
        const int extra = m_panel.ScrollWidth(panel.Height());
        panel.left -= extra;
        right = canvas.right - extra;
        ScreenToClient(&panel);
        m_panel.MoveWindow(panel);
    }
    if (right != canvas.right && right > canvas.left)
        m_canvas.SetWindowPos(nullptr, 0, 0, right - canvas.left, canvas.Height(),
            SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE);
}

void CMyPaintDlg::OnGetMinMaxInfo(MINMAXINFO* info)
{
    CDialog::OnGetMinMaxInfo(info);
    if (!m_ready) return;
    info->ptMinTrackSize = CPoint(m_minimum);
}

void CMyPaintDlg::UpdateTools()
{
    const int width = m_width.GetPos();
    m_canvas.SetBrush(m_color, width, m_eraser);
    SetColorSample(m_color);
    CheckDlgButton(IDC_PEN, !m_panel.Active() && !m_eraser ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_ERASER, !m_panel.Active() && m_eraser ? BST_CHECKED : BST_UNCHECKED);
    for (int id = IDC_INK_BLACK; id <= IDC_INK_PURPLE; ++id)
        CheckDlgButton(id, Palette[id - IDC_INK_BLACK] == m_color ? BST_CHECKED : BST_UNCHECKED);

    CString label;
    label.Format(L"%d px", width);
    SetDlgItemText(IDC_WIDTH_VALUE, label);
    UpdateStatus();
}

void CMyPaintDlg::UpdateStatus()
{
    auto& doc = m_canvas.Document();
    const CString caption = (doc.Modified() ? L"* " : L"") + m_name +
        (m_panel.Modified() ? L" [측정 미저장]" : L"") + L" - MyPaint";
    if (m_caption != caption)
    {
        m_caption = caption;
        SetWindowText(caption);
    }
    auto enable = [&](int id, bool enabled)
    {
        CWnd* button = GetDlgItem(id);
        if ((button->IsWindowEnabled() != FALSE) != enabled)
            button->EnableWindow(enabled);
    };
    enable(IDC_UNDO, doc.CanUndo());
    enable(IDC_REDO, doc.CanRedo());

    CPoint point;
    CString xy = L"X  —     Y  —";
    if (m_canvas.CursorPoint(point))
        xy.Format(L"X  %d     Y  %d", point.x, point.y);
    CString status, tool, zoom;
    const CSize size = doc.Size();
    if (m_panel.Active())
    {
        tool = m_panel.ToolName();
        status = m_panel.Hint() + L"      |      " + xy;
    }
    else
    {
        tool.Format(L"%s  %d px", m_eraser ? L"지우개" : L"펜", m_width.GetPos());
        status.Format(L"%s      |      %d × %d px", xy.GetString(), size.cx, size.cy);
    }
    zoom.Format(L"%d%%", m_canvas.ZoomPercent());
    if (m_statusTool != tool)
    {
        m_statusTool = tool;
        SetDlgItemText(IDC_STATUS_TOOL, tool);
    }
    if (m_status != status)
    {
        m_status = status;
        SetDlgItemText(IDC_STATUS, status);
    }
    if (m_zoom != zoom)
    {
        m_zoom = zoom;
        SetDlgItemText(IDC_ZOOM_VALUE, zoom);
    }
}

LRESULT CMyPaintDlg::OnCanvasChanged(WPARAM, LPARAM)
{
    if (m_ready) UpdateStatus();
    return 0;
}

LRESULT CMyPaintDlg::OnMeasureChanged(WPARAM focusCanvas, LPARAM)
{
    if (m_ready)
    {
        if (focusCanvas) m_canvas.SetFocus();
        m_canvas.Invalidate(FALSE);
        UpdateTools();
    }
    return 0;
}

LRESULT CMyPaintDlg::OnMeasureExport(WPARAM, LPARAM)
{
    return SaveImage(SaveMode::Measurements);
}

void CMyPaintDlg::OnHScroll(UINT code, UINT pos, CScrollBar* bar)
{
    CDialog::OnHScroll(code, pos, bar);
    if (m_ready && bar && bar->GetSafeHwnd() == m_width.GetSafeHwnd())
        UpdateTools();
}

void CMyPaintDlg::OnButton(UINT id)
{
    switch (id)
    {
    case IDC_NEW_IMAGE: NewImage(false); return;
    case IDC_OPEN_IMAGE: NewImage(true); return;
    case IDC_SAVE_IMAGE: SaveImage(); return;
    case IDC_UNDO: History(false); return;
    case IDC_REDO: History(true); return;
    case IDC_FIT: m_canvas.ResetView(); return;
    case IDC_ACTUAL: m_canvas.Zoom(2); return;
    case IDC_ZOOM_IN: m_canvas.Zoom(1); return;
    case IDC_ZOOM_OUT: m_canvas.Zoom(-1); return;
    case IDC_MEASURE_PANEL:
        {
            const bool show = IsDlgButtonChecked(id) == BST_CHECKED;
            if (!show)
            {
                m_panel.Deactivate();
                m_panel.ShowWindow(SW_HIDE);
            }
            ResizeDynamicLayout();
            if (show) m_panel.ShowWindow(SW_SHOWNA);
            return;
        }
    case IDC_PEN: m_eraser = false; break;
    case IDC_ERASER: m_eraser = true; break;
    case IDC_CUSTOM_COLOR:
        {
            CColorDialog picker(m_color, CC_FULLOPEN | CC_RGBINIT, this);
            if (picker.DoModal() != IDOK) return;
            m_color = picker.GetColor();
            m_eraser = false;
        }
        break;
    default:
        if (id < IDC_INK_BLACK || id > IDC_INK_PURPLE) return;
        m_color = Palette[id - IDC_INK_BLACK];
        m_eraser = false;
    }
    m_panel.Deactivate();
    UpdateTools();
}

void CMyPaintDlg::History(bool redo)
{
    if (m_canvas.Busy())
    {
        m_canvas.CancelInput();
        return;
    }
    auto& doc = m_canvas.Document();
    if (redo ? doc.Redo() : doc.Undo())
    {
        m_canvas.Invalidate(FALSE);
        UpdateStatus();
    }
}

bool CMyPaintDlg::CommitInput()
{
    if (m_canvas.FinishInput()) return true;
    AfxMessageBox(L"현재 획을 확정하지 못했습니다.", MB_ICONERROR);
    return false;
}

bool CMyPaintDlg::SaveImage(SaveMode mode)
{
    if (!CommitInput()) return false;
    const bool measured = mode == SaveMode::Measurements;
    CString name = m_name;
    if (measured || m_suggestCopy)
    {
        int dot = name.ReverseFind(L'.');
        if (dot > 0) name.Truncate(dot);
        name += measured ? L"_측정.png" : L"_편집.png";
    }
    CFileDialog dlg(FALSE, L"png", name, OFN_OVERWRITEPROMPT | OFN_PATHMUSTEXIST |
        OFN_NOCHANGEDIR | OFN_DONTADDTORECENT, Filters, this);
    dlg.m_ofn.lpstrTitle = measured ? L"측정선과 판정을 포함한 이미지 저장" : L"그림 저장 (측정선 제외)";
    name.MakeLower();
    if (name.Right(4) == L".jpg" || name.Right(5) == L".jpeg") dlg.m_ofn.nFilterIndex = 2;
    if (name.Right(4) == L".bmp") dlg.m_ofn.nFilterIndex = 3;
    if (dlg.DoModal() != IDOK) return false;

    const CString path = dlg.GetPathName();
    if (!PaintDocument::Supported(path))
    {
        AfxMessageBox(L"파일 확장자를 .png, .jpg, .jpeg 또는 .bmp로 지정하세요.", MB_ICONWARNING);
        return false;
    }
    auto& doc = m_canvas.Document();
    bool insufficientSpace = false;
    const bool saved = measured ? m_panel.Export(doc, path, &insufficientSpace) : doc.Save(path);
    if (!saved)
    {
        if (insufficientSpace)
            AfxMessageBox(L"원본 크기에 모든 치수를 겹치지 않게 배치할 수 없어 저장하지 않았습니다.\n"
                L"측정 결과 수를 줄인 뒤 다시 시도하세요.", MB_ICONWARNING);
        else
            AfxMessageBox(L"저장할 수 없습니다. 파일 잠금, 폴더 권한과 남은 공간을 확인하세요.", MB_ICONERROR);
        return false;
    }
    if (!measured)
    {
        m_suggestCopy = false;
        m_name = dlg.GetFileName();
    }
    UpdateStatus();
    return true;
}

bool CMyPaintDlg::ConfirmChanges()
{
    // 저장 도중 획이 사라지지 않도록 먼저 확정하고 변경 여부를 확인한다.
    if (!CommitInput()) return false;
    if (m_canvas.Document().Modified())
    {
        const int answer = MessageBox(L"현재 그림의 변경 내용을 저장할까요?\n일반 저장에는 측정선이 포함되지 않습니다.",
            L"MyPaint", MB_YESNOCANCEL | MB_ICONQUESTION);
        if (answer != IDNO && (answer != IDYES || !SaveImage())) return false;
    }
    if (!m_panel.Modified()) return true;
    const int answer = MessageBox(L"확정된 측정 결과를 포함한 이미지를 별도로 저장할까요?\n"
        L"저장된 이미지에서는 측정선을 개별 편집할 수 없습니다.",
        L"MyPaint", MB_YESNOCANCEL | MB_ICONQUESTION);
    return answer == IDNO || (answer == IDYES && SaveImage(SaveMode::Measurements));
}

void CMyPaintDlg::NewImage(bool open)
{
    if (!ConfirmChanges()) return;
    auto& doc = m_canvas.Document();
    CString name = L"제목 없음";
    if (open)
    {
        CString filters = L"그림 파일 (*.png;*.jpg;*.jpeg;*.bmp)|*.png;*.jpg;*.jpeg;*.bmp|";
        filters += Filters;
        CFileDialog dlg(TRUE, nullptr, nullptr, OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST |
            OFN_NOCHANGEDIR | OFN_DONTADDTORECENT, filters, this);
        if (dlg.DoModal() != IDOK) return;
        if (!doc.Open(dlg.GetPathName()))
        {
            AfxMessageBox(L"이미지를 열 수 없습니다. PNG, JPEG, BMP 형식과 파일 크기를 확인하세요.", MB_ICONWARNING);
            return;
        }
        name = dlg.GetFileName();
    }
    else if (!doc.New())
    {
        AfxMessageBox(L"새 그림을 만들 수 없습니다.", MB_ICONERROR);
        return;
    }
    m_name = name;
    m_suggestCopy = open;
    m_eraser = false;
    m_panel.Reset();
    m_canvas.ResetView();
    UpdateTools();
    m_canvas.SetFocus();
}

void CMyPaintDlg::OnClose()
{
    if (!ConfirmChanges()) return;
    m_ready = false;
    m_canvas.SetOverlay(nullptr);
    CDialog::OnCancel();
}

void CMyPaintDlg::OnCancel()
{
    if (m_canvas.Busy()) m_canvas.CancelInput();
    else m_panel.CancelInput();
    m_canvas.SetFocus();
}

BOOL CMyPaintDlg::PreTranslateMessage(MSG* msg)
{
    if (m_paletteTip.GetSafeHwnd() && msg->message >= WM_MOUSEFIRST && msg->message <= WM_MOUSELAST)
        m_paletteTip.RelayEvent(msg);
    if (m_ready && msg->message == WM_MOUSEWHEEL)
    {
        if (m_panel.ScrollAt(*msg)) return TRUE;
        CRect canvas;
        m_canvas.GetWindowRect(&canvas);
        if (canvas.PtInRect(msg->pt))
        {
            m_canvas.SendMessage(WM_MOUSEWHEEL, msg->wParam, msg->lParam);
            return TRUE;
        }
    }
    if (m_ready && msg->message == WM_KEYDOWN && (::GetKeyState(VK_CONTROL) & 0x8000))
    {
        // 숫자 입력란의 편집 취소가 그림의 실행 취소를 호출하지 않도록 한다.
        if ((msg->wParam == 'Z' || msg->wParam == 'Y') && ::IsChild(m_panel.m_hWnd, msg->hwnd))
        {
            const int id = ::GetDlgCtrlID(msg->hwnd);
            if (id == IDC_REFERENCE_MM || id == IDC_TARGET_MM || id == IDC_TOLERANCE_MM)
                return FALSE;
        }
        switch (msg->wParam)
        {
        case 'N': NewImage(false); return TRUE;
        case 'O': NewImage(true); return TRUE;
        case 'S': SaveImage(); return TRUE;
        case 'Z': History(false); return TRUE;
        case 'Y': History(true); return TRUE;
        case '0': m_canvas.ResetView(); return TRUE;
        case '1': m_canvas.Zoom(2); return TRUE;
        case VK_ADD: case VK_OEM_PLUS: m_canvas.Zoom(1); return TRUE;
        case VK_SUBTRACT: case VK_OEM_MINUS: m_canvas.Zoom(-1); return TRUE;
        }
    }
    return CDialog::PreTranslateMessage(msg);
}

#include "pch.h"
#include "Resource.h"
#include "MeasurePanel.h"
#include "MeasurementRenderer.h"
#include <afxlayout.h>
#include <algorithm>
#include <limits>

BEGIN_MESSAGE_MAP(CMeasurePanel, CThemedDialog)
    ON_WM_VSCROLL()
    ON_BN_CLICKED(IDC_PICK_REFERENCE, &CMeasurePanel::OnReference)
    ON_EN_CHANGE(IDC_REFERENCE_MM, &CMeasurePanel::OnLengthChange)
    ON_BN_CLICKED(IDC_APPLY_REFERENCE, &CMeasurePanel::OnApply)
    ON_BN_CLICKED(IDC_USE_INSPECTION, &CMeasurePanel::OnCondition)
    ON_BN_CLICKED(IDC_START_MEASURE, &CMeasurePanel::OnMeasure)
    ON_BN_CLICKED(IDC_DELETE_RESULT, &CMeasurePanel::OnDelete)
    ON_BN_CLICKED(IDC_RESET_MEASURES, &CMeasurePanel::OnReset)
    ON_BN_CLICKED(IDC_EXPORT_MEASURES, &CMeasurePanel::OnExport)
    ON_NOTIFY(LVN_GETDISPINFO, IDC_RESULTS, &CMeasurePanel::OnResultText)
    ON_NOTIFY(LVN_ITEMCHANGED, IDC_RESULTS, &CMeasurePanel::OnSelection)
    ON_NOTIFY(LVN_KEYDOWN, IDC_RESULTS, &CMeasurePanel::OnResultKey)
    ON_NOTIFY(NM_CUSTOMDRAW, IDC_RESULTS, &CMeasurePanel::OnResultDraw)
END_MESSAGE_MAP()

bool CMeasurePanel::Initialize(CWnd* parent)
{
    return Create(IDD_MEASURE_PANEL, parent) && m_ready;
}

void CMeasurePanel::DoDataExchange(CDataExchange* dx)
{
    CDialog::DoDataExchange(dx);
    DDX_Control(dx, IDC_RESULTS, m_results);
}

BOOL CMeasurePanel::OnInitDialog()
{
    CThemedDialog::OnInitDialog();
    m_results.SetExtendedStyle(LVS_EX_FULLROWSELECT | LVS_EX_DOUBLEBUFFER);
    if (!HighContrast())
    {
        m_results.SetBkColor(PaintStyle::Surface);
        m_results.SetTextColor(PaintStyle::Text);
    }
    CRect rect;
    m_results.GetClientRect(&rect);
    const int usable = rect.Width() - ::GetSystemMetricsForDpi(SM_CXVSCROLL, ::GetDpiForWindow(m_hWnd));
    const int pad = m_results.GetStringWidth(L"000");
    const int number = m_results.GetStringWidth(L"번호") + pad;
    const int result = m_results.GetStringWidth(L"PASS") + pad;
    if (m_results.InsertColumn(0, L"번호", LVCFMT_LEFT, number) < 0 ||
        m_results.InsertColumn(1, L"길이(mm)", LVCFMT_RIGHT,
            (std::max)(usable - number - result, m_results.GetStringWidth(L"길이(mm)") + pad)) < 0 ||
        m_results.InsertColumn(2, L"판정", LVCFMT_CENTER, result) < 0) return TRUE;
    // 목록 머리글과 한 행을 남긴 뒤부터는 패널만 스크롤한다.
    CRect panel;
    GetClientRect(&panel);
    m_contentHeight = panel.Height();
    if (auto* columns = m_results.GetHeaderCtrl())
    {
        CRect header;
        columns->GetWindowRect(&header);
        if (header.Height() > 0)
            m_contentHeight -= (std::max)(0, rect.Height() - 2 * header.Height());
    }
    if (GetDynamicLayout()) GetDynamicLayout()->SetMinSize(CSize(0, m_contentHeight));
    m_ready = true;
    UpdateControls();
    return TRUE;
}

int CMeasurePanel::ScrollWidth(int height) const
{
    return height < m_contentHeight ? ::GetSystemMetricsForDpi(SM_CXVSCROLL, ::GetDpiForWindow(m_hWnd)) : 0;
}

void CMeasurePanel::ResizeDynamicLayout()
{
    if (!m_ready || m_arranging) return;
    m_arranging = true;
    CRect client;
    GetClientRect(&client);
    // MFC는 리소스의 초기 위치를 기준으로 배치하므로 기존 스크롤을 먼저 되돌린다.
    if (m_scroll) ScrollWindow(0, m_scroll);
    SCROLLINFO info{ sizeof(info), SIF_RANGE | SIF_PAGE | SIF_POS };
    info.nMax = m_contentHeight - 1;
    info.nPage = static_cast<UINT>((std::max)(1, client.Height()));
    info.nPos = m_scroll;
    SetScrollInfo(SB_VERT, &info);
    CDialog::ResizeDynamicLayout();
    m_scroll = GetScrollPos(SB_VERT);
    if (m_scroll) ScrollWindow(0, -m_scroll);
    m_arranging = false;
}

void CMeasurePanel::ScrollTo(int offset)
{
    offset = (std::max)(0, (std::min)(offset, GetScrollLimit(SB_VERT)));
    if (m_scroll == offset) return;
    SetScrollPos(SB_VERT, offset);
    ScrollWindow(0, m_scroll - offset);
    m_scroll = offset;
}

void CMeasurePanel::OnVScroll(UINT code, UINT pos, CScrollBar* bar)
{
    CRect client;
    GetClientRect(&client);
    const int line = PaintStyle::Pixels(m_hWnd, 24);
    switch (code)
    {
    case SB_LINEUP: ScrollTo(m_scroll - line); break;
    case SB_LINEDOWN: ScrollTo(m_scroll + line); break;
    case SB_PAGEUP: ScrollTo(m_scroll - client.Height()); break;
    case SB_PAGEDOWN: ScrollTo(m_scroll + client.Height()); break;
    case SB_TOP: ScrollTo(0); break;
    case SB_BOTTOM: ScrollTo(m_contentHeight); break;
    case SB_THUMBPOSITION: case SB_THUMBTRACK: ScrollTo(pos); break;
    default: CDialog::OnVScroll(code, pos, bar); break;
    }
}

bool CMeasurePanel::ScrollAt(const MSG& wheel)
{
    if (!IsWindowVisible()) return false;
    CRect panel, list;
    GetWindowRect(&panel);
    if (!panel.PtInRect(wheel.pt)) return false;
    m_results.GetWindowRect(&list);
    if (list.PtInRect(wheel.pt) && (m_results.GetStyle() & WS_VSCROLL))
    {
        m_results.SendMessage(WM_MOUSEWHEEL, wheel.wParam, wheel.lParam);
        return true;
    }
    if (!(GetStyle() & WS_VSCROLL)) return false;
    m_wheel += GET_WHEEL_DELTA_WPARAM(wheel.wParam);
    ScrollTo(m_scroll - (m_wheel / WHEEL_DELTA) * PaintStyle::Pixels(m_hWnd, 48));
    m_wheel %= WHEEL_DELTA;
    return true;
}

void CMeasurePanel::RevealFocus()
{
    CWnd* child = GetFocus();
    if (!child || !IsChild(child) || !(GetStyle() & WS_VSCROLL)) return;
    CRect rect, client;
    child->GetWindowRect(&rect);
    ScreenToClient(&rect);
    GetClientRect(&client);
    if (rect.top < 0) ScrollTo(m_scroll + rect.top);
    else if (rect.bottom > client.bottom) ScrollTo(m_scroll + rect.bottom - client.bottom);
}

BOOL CMeasurePanel::PreTranslateMessage(MSG* message)
{
    const BOOL handled = CDialog::PreTranslateMessage(message);
    if (message->message == WM_KEYDOWN && message->wParam == VK_TAB) RevealFocus();
    return handled;
}

void CMeasurePanel::Notify(bool focusCanvas)
{
    GetParent()->SendMessage(WM_MEASURE_CHANGED, focusCanvas);
}

int CMeasurePanel::Selected() const
{
    if (!m_results.GetSafeHwnd()) return -1;
    const int index = m_results.GetNextItem(-1, LVNI_SELECTED);
    return index >= 0 && static_cast<size_t>(index) < m_data.Items().size() ? index : -1;
}

bool CMeasurePanel::LengthChanged() const
{
    if (!m_data.Calibrated()) return false;
    CString text;
    GetDlgItemText(IDC_REFERENCE_MM, text);
    return text.Trim() != m_appliedLength;
}

void CMeasurePanel::UpdateControls()
{
    const bool reference = m_tool == Tool::Reference;
    const bool distance = m_tool == Tool::Distance;
    const bool pending = LengthChanged();
    const bool inspect = IsDlgButtonChecked(IDC_USE_INSPECTION) == BST_CHECKED;
    CheckDlgButton(IDC_PICK_REFERENCE, reference ? BST_CHECKED : BST_UNCHECKED);
    CheckDlgButton(IDC_START_MEASURE, distance ? BST_CHECKED : BST_UNCHECKED);
    GetDlgItem(IDC_REFERENCE_MM)->EnableWindow(!distance);
    GetDlgItem(IDC_APPLY_REFERENCE)->EnableWindow(reference ? m_points == 2 : pending);
    GetDlgItem(IDC_TARGET_MM)->EnableWindow(inspect);
    GetDlgItem(IDC_TOLERANCE_MM)->EnableWindow(inspect);
    GetDlgItem(IDC_START_MEASURE)->EnableWindow(!reference && !pending && m_data.Calibrated());
    GetDlgItem(IDC_DELETE_RESULT)->EnableWindow(Selected() >= 0);
    GetDlgItem(IDC_EXPORT_MEASURES)->EnableWindow(!reference && !pending && m_data.Calibrated());

    CString scale = L"기준선 미설정";
    if (reference && m_points == 2) scale = L"실제 길이 입력 후 적용";
    else if (pending) scale = L"변경한 길이를 적용하세요.";
    else if (m_data.Calibrated())
        scale.Format(m_data.Scale() < 0.00005 ? L"기준 배율   %.4g mm/px" : L"기준 배율   %.4f mm/px", m_data.Scale());
    SetDlgItemText(IDC_SCALE_INFO, scale);
}

LPCTSTR CMeasurePanel::ToolName() const
{
    return m_tool == Tool::Reference ? L"기준선" : L"거리 측정";
}

CString CMeasurePanel::Hint() const
{
    if (m_points == 2) return L"실제 길이(mm)를 입력하고 적용하세요.";
    return m_points == 0 ? L"첫 번째 점을 선택하세요." : L"두 번째 점을 선택하세요.";
}

void CMeasurePanel::SetTool(Tool tool)
{
    if (m_tool == Tool::Reference) SetDlgItemText(IDC_REFERENCE_MM, m_appliedLength);
    m_tool = tool;
    m_points = 0;
    UpdateControls();
    Notify(true);
}

void CMeasurePanel::Deactivate()
{
    if (Active()) SetTool(Tool::Off);
}

void CMeasurePanel::CancelInput()
{
    // 연속 측정 중 ESC 한 번으로 미완성 선만 취소한다.
    if (m_tool == Tool::Distance && m_points == 1) SetTool(Tool::Distance);
    else if (!Active() && LengthChanged()) SetDlgItemText(IDC_REFERENCE_MM, m_appliedLength);
    else Deactivate();
}

void CMeasurePanel::OnReference()
{
    SetTool(m_tool == Tool::Reference ? Tool::Off : Tool::Reference);
}

void CMeasurePanel::OnLengthChange()
{
    if (m_ready) UpdateControls();
}

void CMeasurePanel::OnOK()
{
    if (GetFocus() == GetDlgItem(IDC_REFERENCE_MM) &&
        GetDlgItem(IDC_APPLY_REFERENCE)->IsWindowEnabled()) OnApply();
}

bool CMeasurePanel::ReadMM(int id, double& value)
{
    CString text;
    GetDlgItemText(id, text);
    const bool zero = id == IDC_TOLERANCE_MM;
    if (MeasurementManager::ParseMM(text, zero, value)) return true;
    CString message;
    message.Format(L"%s\n숫자는 최대 %d자리이며 소수점은 점(.)으로 입력하세요.",
        zero ? L"허용오차는 0 이상이어야 합니다." : L"길이와 목표 치수는 0보다 커야 합니다.",
        std::numeric_limits<double>::digits10);
    AfxMessageBox(message, MB_ICONWARNING);
    GetDlgItem(id)->SetFocus();
    RevealFocus();
    SendDlgItemMessage(id, EM_SETSEL, 0, -1);
    return false;
}

void CMeasurePanel::OnApply()
{
    if (m_tool == Tool::Reference ? m_points != 2 : !m_data.Calibrated()) return;
    double mm;
    if (!ReadMM(IDC_REFERENCE_MM, mm)) return;
    const MeasureLine line = m_tool == Tool::Reference ? m_draft : m_data.Reference();
    if (!m_data.Calibrate(line, mm))
    {
        AfxMessageBox(L"기준선과 실제 길이를 확인하세요.", MB_ICONWARNING);
        return;
    }
    GetDlgItemText(IDC_REFERENCE_MM, m_appliedLength);
    m_appliedLength.Trim();
    RefreshResults(Selected());
    SetTool(Tool::Off);
}

void CMeasurePanel::OnCondition()
{
    UpdateControls();
}

bool CMeasurePanel::ReadCondition(Inspection& condition)
{
    condition.enabled = IsDlgButtonChecked(IDC_USE_INSPECTION) == BST_CHECKED;
    return !condition.enabled || (ReadMM(IDC_TARGET_MM, condition.target) &&
        ReadMM(IDC_TOLERANCE_MM, condition.tolerance));
}

void CMeasurePanel::OnMeasure()
{
    Inspection condition;
    if (m_tool == Tool::Distance) Deactivate();
    else if (m_data.Calibrated() && !LengthChanged() && ReadCondition(condition)) SetTool(Tool::Distance);
    else UpdateControls();
}

void CMeasurePanel::Pick(CPoint point)
{
    if (!Active() || m_points == 2) return;
    if (!m_points)
    {
        m_draft.from = point;
        m_points = 1;
        Notify();
        return;
    }
    if (point == m_draft.from)
    {
        AfxMessageBox(L"첫 번째 점과 다른 위치를 선택하세요.", MB_ICONINFORMATION);
        return;
    }
    m_draft.to = point;
    if (m_tool == Tool::Reference)
    {
        m_points = 2;
        UpdateControls();
        GetDlgItem(IDC_REFERENCE_MM)->SetFocus();
        RevealFocus();
        SendDlgItemMessage(IDC_REFERENCE_MM, EM_SETSEL, 0, -1);
    }
    else
    {
        Inspection condition;
        if (!ReadCondition(condition)) return;
        if (!m_data.Add(m_draft, condition))
        {
            AfxMessageBox(L"측정 결과를 추가할 수 없습니다.", MB_ICONERROR);
            return;
        }
        m_points = 0;
        RefreshResults(static_cast<int>(m_data.Items().size()) - 1);
    }
    Notify();
}

bool CMeasurePanel::DrawOverlay(Gdiplus::Graphics& g, CSize original, const CRect& image,
    UINT dpi, const CPoint* cursor) const
{
    if (!m_data.Calibrated() && !m_points) return true;
    MeasurePreview preview;
    preview.selected = Selected();
    preview.reference = m_tool == Tool::Reference;
    preview.showLine = m_points != 0;
    preview.line = m_draft;
    if (m_points == 1) preview.line.to = cursor ? *cursor : m_draft.from;
    return MeasurementRenderer::Draw(g, m_data, original, image, dpi, &preview);
}

bool CMeasurePanel::Export(const PaintDocument& document, const CString& path, bool* insufficientSpace)
{
    if (insufficientSpace) *insufficientSpace = false;
    if (!m_data.Calibrated()) return false;
    const bool saved = document.Export(path, [this, insufficientSpace](Gdiplus::Graphics& g, const CRect& image)
    {
        return MeasurementRenderer::Draw(g, m_data, image.Size(), image, 0, nullptr, insufficientSpace);
    });
    if (saved) m_data.MarkExported();
    return saved;
}

// 가상 목록의 각 행은 별도 복사본 없이 측정 데이터에서 표시한다.
void CMeasurePanel::RefreshResults(int selection)
{
    m_refreshing = true;
    const auto& items = m_data.Items();
    const int count = static_cast<int>(items.size());
    m_results.SetItemState(-1, 0, LVIS_SELECTED | LVIS_FOCUSED);
    m_results.SetItemCountEx(count, LVSICF_NOSCROLL);
    if (selection >= 0 && selection < count)
    {
        const UINT state = LVIS_SELECTED | LVIS_FOCUSED;
        m_results.SetItemState(selection, state, state);
        m_results.EnsureVisible(selection, FALSE);
    }
    m_results.Invalidate();
    m_refreshing = false;
    int pass = 0, fail = 0;
    for (const auto& item : items)
    {
        switch (item.Result())
        {
        case Verdict::Pass: ++pass; break;
        case Verdict::Fail: ++fail; break;
        default: break;
        }
    }
    CString summary;
    summary.Format(L"총 %d개", count);
    SetDlgItemText(IDC_RESULT_SUMMARY, summary);
    summary.Format(L"PASS %d", pass);
    SetDlgItemText(IDC_PASS_COUNT, summary);
    summary.Format(L"FAIL %d", fail);
    SetDlgItemText(IDC_FAIL_COUNT, summary);
    UpdateControls();
}

void CMeasurePanel::OnResultText(NMHDR* header, LRESULT* result)
{
    *result = 0;
    auto& row = reinterpret_cast<NMLVDISPINFO*>(header)->item;
    if (!(row.mask & LVIF_TEXT) || !row.pszText || row.cchTextMax <= 0 ||
        row.iItem < 0 || static_cast<size_t>(row.iItem) >= m_data.Items().size()) return;
    const auto& item = m_data.Items()[row.iItem];
    CString text;
    switch (row.iSubItem)
    {
    case 0: text.Format(L"%u", item.number); break;
    case 1: text = MeasurementRenderer::LengthText(item); break;
    case 2: text = MeasurementRenderer::ResultText(item.Result()); break;
    }
    wcsncpy_s(row.pszText, row.cchTextMax, text.GetString(), _TRUNCATE);
}

void CMeasurePanel::OnResultDraw(NMHDR* header, LRESULT* result)
{
    *result = CDRF_DODEFAULT;
    if (HighContrast()) return;
    auto& draw = *reinterpret_cast<NMLVCUSTOMDRAW*>(header);
    switch (draw.nmcd.dwDrawStage)
    {
    case CDDS_PREPAINT:
        *result = CDRF_NOTIFYITEMDRAW;
        break;
    case CDDS_ITEMPREPAINT:
        *result = CDRF_NOTIFYSUBITEMDRAW;
        break;
    case CDDS_ITEMPREPAINT | CDDS_SUBITEM:
        {
            const size_t index = draw.nmcd.dwItemSpec;
            if (index >= m_data.Items().size()) break;
            // 테마에 따라 CDIS_SELECTED가 다른 행에도 설정될 수 있다.
            // 포커스가 있는 선택 행은 시스템의 강조색과 글자색을 함께 유지한다.
            if (::GetFocus() == m_results.m_hWnd &&
                m_results.GetItemState(static_cast<int>(index), LVIS_SELECTED)) break;
            draw.clrText = PaintStyle::Text;
            if (draw.iSubItem == 2)
            {
                const auto verdict = m_data.Items()[index].Result();
                if (verdict == Verdict::Pass) draw.clrText = PaintStyle::Pass;
                if (verdict == Verdict::Fail) draw.clrText = PaintStyle::Fail;
                *result = CDRF_NEWFONT;
            }
            break;
        }
    }
}

void CMeasurePanel::OnSelection(NMHDR* header, LRESULT* result)
{
    *result = 0;
    const auto* change = reinterpret_cast<NMLISTVIEW*>(header);
    if (!m_ready || m_refreshing || !((change->uNewState ^ change->uOldState) & LVIS_SELECTED)) return;
    CWnd* remove = GetDlgItem(IDC_DELETE_RESULT);
    if (!remove) return;
    remove->EnableWindow(Selected() >= 0);
    Notify();
}

void CMeasurePanel::OnResultKey(NMHDR* header, LRESULT* result)
{
    *result = 0;
    if (reinterpret_cast<NMLVKEYDOWN*>(header)->wVKey == VK_DELETE) OnDelete();
}

void CMeasurePanel::OnDelete()
{
    const int index = Selected();
    if (index < 0) return;
    m_data.Remove(index);
    RefreshResults((std::min)(index, static_cast<int>(m_data.Items().size()) - 1));
    Notify();
}

void CMeasurePanel::Reset()
{
    ScrollTo(0);
    m_tool = Tool::Off;
    m_points = 0;
    m_data.Reset();
    m_appliedLength.Empty();
    for (int id : { IDC_REFERENCE_MM, IDC_TARGET_MM, IDC_TOLERANCE_MM })
        SetDlgItemText(id, L"");
    CheckDlgButton(IDC_USE_INSPECTION, BST_UNCHECKED);
    RefreshResults(-1);
    Notify(true);
}

void CMeasurePanel::OnReset()
{
    if (MessageBox(L"기준선과 판정 조건, 모든 측정 결과를 초기화할까요?\n그림은 그대로 유지됩니다.",
        L"측정 초기화", MB_YESNO | MB_DEFBUTTON2 | MB_ICONQUESTION) == IDYES) Reset();
}

void CMeasurePanel::OnExport()
{
    GetParent()->SendMessage(WM_MEASURE_EXPORT);
}

#include "pch.h"
#include "PaintCanvas.h"
#include "PaintStyle.h"

#include <algorithm>
#include <cmath>

BEGIN_MESSAGE_MAP(CPaintCanvas, CStatic)
    ON_WM_PAINT()
    ON_WM_PRINTCLIENT()
    ON_WM_ERASEBKGND()
    ON_WM_SIZE()
    ON_WM_SETCURSOR()
    ON_WM_LBUTTONDOWN()
    ON_WM_LBUTTONDBLCLK()
    ON_WM_LBUTTONUP()
    ON_WM_MBUTTONDOWN()
    ON_WM_MBUTTONDBLCLK()
    ON_WM_MBUTTONUP()
    ON_WM_MOUSEMOVE()
    ON_WM_MOUSELEAVE()
    ON_WM_MOUSEWHEEL()
    ON_WM_CAPTURECHANGED()
    ON_WM_CANCELMODE()
END_MESSAGE_MAP()

namespace
{
    MOUSEMOVEPOINT Sample(const CWnd& window, CPoint point)
    {
        window.ClientToScreen(&point);
        return { static_cast<int>(point.x & 0xffff), static_cast<int>(point.y & 0xffff),
            static_cast<DWORD>(::GetMessageTime()), 0 };
    }

    bool SameSample(const MOUSEMOVEPOINT& a, const MOUSEMOVEPOINT& b)
    {
        return a.time == b.time && (a.x & 0xffff) == b.x && (a.y & 0xffff) == b.y;
    }

    void ReportInputError()
    {
        AfxMessageBox(L"그리기를 완료하지 못해 이번 획을 취소했습니다.", MB_ICONWARNING);
    }
}

void CPaintCanvas::SetBrush(COLORREF color, int width, bool eraser)
{
    m_color = color;
    m_width = width;
    m_eraser = eraser;
}

void CPaintCanvas::Changed(bool redraw)
{
    if (redraw)
        Invalidate(FALSE);
    GetParent()->SendMessage(WM_PAINTCANVAS_CHANGED);
}

double CPaintCanvas::FitScale() const
{
    const CSize size = m_document.Size();
    if (size.cx <= 0 || size.cy <= 0)
        return 1.0;

    CRect client;
    GetClientRect(&client);
    const int margin = MulDiv(18, ::GetDpiForWindow(m_hWnd), 96);
    const double width = (std::max)(1, client.Width() - 2 * margin);
    const double height = (std::max)(1, client.Height() - 2 * margin);
    return (std::min)(width / size.cx, height / size.cy);
}

CRect CPaintCanvas::ImageRect() const
{
    const CSize size = m_document.Size();
    if (size.cx <= 0 || size.cy <= 0)
        return CRect(0, 0, 0, 0);

    CRect client;
    GetClientRect(&client);
    const double scale = m_scale > 0 ? m_scale : FitScale();
    const int width = (std::max)(1, static_cast<int>(size.cx * scale + 0.5));
    const int height = (std::max)(1, static_cast<int>(size.cy * scale + 0.5));
    const CPoint origin((client.Width() - width) / 2, (client.Height() - height) / 2);
    return CRect(origin + m_pan, CSize(width, height));
}

CPoint CPaintCanvas::ToImage(CPoint point, const CRect& rect) const
{
    // 화면 픽셀 중심의 원본 좌표를 구한다. 경계 밖의 선은 문서에서 자른다.
    const CSize size = m_document.Size();
    return CPoint(
        static_cast<int>(std::floor((point.x - rect.left + 0.5) * size.cx / rect.Width())),
        static_cast<int>(std::floor((point.y - rect.top + 0.5) * size.cy / rect.Height())));
}

bool CPaintCanvas::CursorPoint(CPoint& p) const
{
    CPoint point;
    if (!::GetCursorPos(&point))
        return false;
    ScreenToClient(&point);
    CRect client;
    GetClientRect(&client);
    const CRect rect = ImageRect();
    if (!client.PtInRect(point) || !rect.PtInRect(point))
        return false;
    p = ToImage(point, rect);
    return true;
}

int CPaintCanvas::ZoomPercent() const
{
    // 표시용 사각형의 긴 변을 기준으로 픽셀 반올림까지 반영한다.
    const CSize size = m_document.Size();
    const CRect bounds = ImageRect();
    if (bounds.IsRectEmpty()) return 100;
    const int percent = size.cx >= size.cy ? MulDiv(bounds.Width(), 100, size.cx)
                                           : MulDiv(bounds.Height(), 100, size.cy);
    return (std::max)(1, percent);
}

void CPaintCanvas::ResetView()
{
    Zoom(0);
}

void CPaintCanvas::Zoom(int direction)
{
    CRect client;
    GetClientRect(&client);
    ZoomAt(direction, client.CenterPoint());
}

void CPaintCanvas::ZoomAt(int direction, CPoint anchor)
{
    const CRect before = ImageRect();
    if (Busy() || before.IsRectEmpty())
        return;

    if (direction == 0 || direction == 2)
    {
        m_scale = direction == 2 ? 1.0 : 0.0;
        m_pan = CSize(0, 0);
        m_wheel = 0;
    }
    else
    {
        const double fit = FitScale();
        const double scale = m_scale > 0 ? m_scale : fit;
        m_scale = direction > 0 ? (std::min)(scale * 1.25, (std::max)(fit, 32.0))
                                : (std::max)(scale / 1.25, (std::min)(fit, 0.05));
        if (!before.PtInRect(anchor))
            anchor = before.CenterPoint();
        const CRect after = ImageRect();
        m_pan.cx += anchor.x - after.left - MulDiv(anchor.x - before.left, after.Width(), before.Width());
        m_pan.cy += anchor.y - after.top - MulDiv(anchor.y - before.top, after.Height(), before.Height());
        LimitPan();
    }
    Changed();
}

BOOL CPaintCanvas::OnMouseWheel(UINT, short delta, CPoint point)
{
    ScreenToClient(&point);
    CRect client;
    GetClientRect(&client);
    if (!Busy() && client.PtInRect(point))
    {
        m_wheel += delta;
        while (std::abs(m_wheel) >= WHEEL_DELTA)
        {
            const int direction = m_wheel > 0 ? 1 : -1;
            m_wheel -= direction * WHEEL_DELTA;
            ZoomAt(direction, point);
        }
    }
    return TRUE;
}

void CPaintCanvas::Render(CDC& dc, const CRect& client)
{
    dc.FillSolidRect(client, PaintStyle::Workspace);
    const CRect image = ImageRect();
    if (image.IsRectEmpty())
        return;

    // 화면에만 종이 경계를 표시한다. 원본 크기와 마우스 좌표는 그대로 둔다.
    CRect frame(image);
    frame.InflateRect(1, 1);
    dc.Draw3dRect(frame, PaintStyle::Divider, PaintStyle::Divider);
    {
        Gdiplus::Graphics graphics(dc.GetSafeHdc());
        if (m_document.Draw(graphics, image))
        {
            if (!m_overlay) return;
            CPoint point;
            const CPoint* cursor = m_overlay->Previewing() && CursorPoint(point) ? &point : nullptr;
            if (m_overlay->DrawOverlay(graphics, m_document.Size(), image,
                ::GetDpiForWindow(m_hWnd), cursor)) return;
        }
    }
    CRect textRect(client);
    dc.DrawText(L"이미지를 표시할 수 없습니다.", -1, &textRect, DT_SINGLELINE | DT_CENTER | DT_VCENTER);
}

LRESULT CPaintCanvas::OnPrintClient(CDC* dc, UINT)
{
    CRect client;
    GetClientRect(&client);
    if (dc && !client.IsRectEmpty()) Render(*dc, client);
    return 0;
}

void CPaintCanvas::OnPaint()
{
    CPaintDC dc(this);
    CRect client;
    GetClientRect(&client);
    if (client.IsRectEmpty())
        return;

    CDC memory;
    CBitmap bitmap;
    if (!memory.CreateCompatibleDC(&dc) ||
        !bitmap.CreateCompatibleBitmap(&dc, client.Width(), client.Height()))
    {
        Render(dc, client);
        return;
    }
    CBitmap* old = memory.SelectObject(&bitmap);
    Render(memory, client);
    dc.BitBlt(0, 0, client.Width(), client.Height(), &memory, 0, 0, SRCCOPY);
    memory.SelectObject(old);
}

BOOL CPaintCanvas::OnEraseBkgnd(CDC*)
{
    return TRUE;
}

void CPaintCanvas::OnSize(UINT type, int cx, int cy)
{
    CStatic::OnSize(type, cx, cy);
    if (m_document.Size().cx > 0 && cx > 0 && cy > 0)
    {
        LimitPan();
        Changed();
    }
}

BOOL CPaintCanvas::OnSetCursor(CWnd*, UINT, UINT)
{
    CPoint pixel;
    LPCTSTR cursor = m_mode == Mode::Pan ? IDC_SIZEALL :
        (m_mode == Mode::Draw || CursorPoint(pixel)) ? IDC_CROSS : IDC_ARROW;
    ::SetCursor(::LoadCursor(nullptr, cursor));
    return TRUE;
}

void CPaintCanvas::OnLButtonDown(UINT, CPoint point)
{
    const CRect rect = ImageRect();
    if (Busy() || !rect.PtInRect(point))
        return;
    SetFocus();
    if (m_overlay && m_overlay->Active())
    {
        m_overlay->Pick(ToImage(point, rect));
        return;
    }
    SetCapture();
    if (::GetCapture() != m_hWnd)
        return;
    if (!m_document.Begin(ToImage(point, rect), m_color, m_width, m_eraser))
    {
        EndCapture();
        ReportInputError();
        return;
    }
    m_previous = Sample(*this, point);
    m_mode = Mode::Draw;
    Changed();
}

bool CPaintCanvas::Append(CPoint point)
{
    const CRect rect = ImageRect();
    MOUSEMOVEPOINT current = Sample(*this, point);
    MOUSEMOVEPOINT history[64]{};
    const int count = ::GetMouseMovePointsEx(sizeof(current), &current, history, 64, GMMP_USE_DISPLAY_POINTS);

    // 두 메시지 모두 좌표와 시간이 일치해야 그 사이의 생략된 이동을 복원한다.
    if (count > 2 && SameSample(history[0], current))
    {
        int index = 1;
        while (index < count && !SameSample(history[index], m_previous))
            ++index;
        if (index < count)
        {
            while (--index > 0)
            {
                const auto& sample = history[index];
                CPoint intermediate(static_cast<short>(sample.x), static_cast<short>(sample.y));
                ScreenToClient(&intermediate);
                if (!m_document.Extend(ToImage(intermediate, rect)))
                    return false;
            }
        }
    }
    m_previous = current;
    return m_document.Extend(ToImage(point, rect));
}

void CPaintCanvas::OnLButtonUp(UINT, CPoint point)
{
    if (m_mode != Mode::Draw)
        return;
    if (!Append(point))
    {
        EndCapture();
        ReportInputError();
    }
    else if (!FinishInput())
        ReportInputError();
}

void CPaintCanvas::OnMButtonDown(UINT, CPoint point)
{
    if (Busy() || ImageRect().IsRectEmpty())
        return;
    SetFocus();
    SetCapture();
    if (::GetCapture() != m_hWnd)
        return;
    m_mode = Mode::Pan;
    m_startPoint = point;
    m_startPan = m_pan;
    ::SetCursor(::LoadCursor(nullptr, IDC_SIZEALL));
    Changed(false);
}

void CPaintCanvas::LimitPan()
{
    // 화면을 줄이거나 이동해도 그림 일부를 잡을 수 있게 남긴다.
    CRect client;
    GetClientRect(&client);
    const CRect image = ImageRect();
    const LONG dx = (std::max)(0, (image.Width() + client.Width()) / 2 - 24);
    const LONG dy = (std::max)(0, (image.Height() + client.Height()) / 2 - 24);
    m_pan.cx = (std::max)(-dx, (std::min)(dx, m_pan.cx));
    m_pan.cy = (std::max)(-dy, (std::min)(dy, m_pan.cy));
}

void CPaintCanvas::OnMButtonUp(UINT, CPoint point)
{
    if (m_mode == Mode::Pan)
    {
        m_pan = m_startPan + (point - m_startPoint);
        LimitPan();
        FinishInput();
    }
}

void CPaintCanvas::OnMouseMove(UINT, CPoint point)
{
    if (!m_tracking)
    {
        TRACKMOUSEEVENT track{ sizeof(track), TME_LEAVE, m_hWnd, 0 };
        m_tracking = ::TrackMouseEvent(&track) != FALSE;
    }
    if (m_mode == Mode::Draw && !Append(point))
    {
        EndCapture();
        ReportInputError();
        return;
    }
    if (m_mode == Mode::Pan)
    {
        m_pan = m_startPan + (point - m_startPoint);
        LimitPan();
    }
    Changed(Busy() || (m_overlay && m_overlay->Previewing()));
}

void CPaintCanvas::OnMouseLeave()
{
    m_tracking = false;
    Changed(m_overlay && m_overlay->Previewing());
}

void CPaintCanvas::EndCapture()
{
    m_mode = Mode::Idle;
    if (::GetCapture() == m_hWnd)
        ::ReleaseCapture();
    Changed();
}

bool CPaintCanvas::FinishInput()
{
    if (!Busy())
        return true;
    const bool ok = m_mode != Mode::Draw || m_document.Finish();
    EndCapture();
    return ok;
}

void CPaintCanvas::CancelInput()
{
    if (!Busy())
        return;
    if (m_mode == Mode::Draw)
        m_document.Cancel();
    else
        m_pan = m_startPan;
    EndCapture();
}

BOOL CPaintCanvas::PreTranslateMessage(MSG* message)
{
    if (Busy() && message->message == WM_KEYDOWN && message->wParam == VK_ESCAPE)
    {
        CancelInput();
        return TRUE;
    }
    return CStatic::PreTranslateMessage(message);
}

void CPaintCanvas::OnCaptureChanged(CWnd* window)
{
    CancelInput();
    CStatic::OnCaptureChanged(window);
}

void CPaintCanvas::OnCancelMode()
{
    CancelInput();
    CStatic::OnCancelMode();
}

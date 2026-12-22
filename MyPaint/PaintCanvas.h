#pragma once

#include "PaintDocument.h"

constexpr UINT WM_PAINTCANVAS_CHANGED = WM_APP + 42;

// 도구의 좌표 입력과 표시만 위임한다. 문서의 잉크와 실행 취소 기록은 건드리지 않는다.
class CanvasOverlay
{
public:
    virtual bool Active() const = 0;
    virtual bool Previewing() const = 0;
    virtual void Pick(CPoint point) = 0;
    virtual bool DrawOverlay(Gdiplus::Graphics& g, CSize original, const CRect& image,
        UINT dpi, const CPoint* cursor) const = 0;

protected:
    ~CanvasOverlay() = default;
};

class CPaintCanvas : public CStatic
{
public:
    PaintDocument& Document() { return m_document; }
    void SetOverlay(CanvasOverlay* overlay) { m_overlay = overlay; }
    void SetBrush(COLORREF color, int width, bool eraser);
    void ResetView();
    void Zoom(int direction);
    int ZoomPercent() const;
    bool CursorPoint(CPoint& p) const;
    bool FinishInput();
    void CancelInput();
    bool Busy() const { return m_mode != Mode::Idle; }

protected:
    BOOL PreTranslateMessage(MSG* message) override;
    afx_msg void OnPaint();
    afx_msg LRESULT OnPrintClient(CDC* dc, UINT flags);
    afx_msg BOOL OnEraseBkgnd(CDC*);
    afx_msg void OnSize(UINT type, int cx, int cy);
    afx_msg BOOL OnSetCursor(CWnd*, UINT, UINT);
    afx_msg void OnLButtonDown(UINT flags, CPoint point);
    afx_msg void OnLButtonDblClk(UINT flags, CPoint point) { OnLButtonDown(flags, point); }
    afx_msg void OnLButtonUp(UINT flags, CPoint point);
    afx_msg void OnMButtonDown(UINT flags, CPoint point);
    afx_msg void OnMButtonDblClk(UINT flags, CPoint point) { OnMButtonDown(flags, point); }
    afx_msg void OnMButtonUp(UINT flags, CPoint point);
    afx_msg void OnMouseMove(UINT flags, CPoint point);
    afx_msg void OnMouseLeave();
    afx_msg BOOL OnMouseWheel(UINT flags, short delta, CPoint point);
    afx_msg void OnCaptureChanged(CWnd* window);
    afx_msg void OnCancelMode();
    DECLARE_MESSAGE_MAP()

private:
    enum class Mode { Idle, Draw, Pan };
    void Changed(bool redraw = true);
    void Render(CDC& dc, const CRect& client);
    double FitScale() const;
    CRect ImageRect() const;
    CPoint ToImage(CPoint point, const CRect& rect) const;
    void ZoomAt(int direction, CPoint anchor);
    void LimitPan();
    bool Append(CPoint point);
    void EndCapture();

    PaintDocument m_document;
    CanvasOverlay* m_overlay = nullptr; // 메인 대화 상자가 소유
    COLORREF m_color = RGB(0, 0, 0);
    int m_width = 1;
    bool m_eraser = false;

    double m_scale = 0.0; // 0이면 창 크기에 맞춘다.
    CSize m_pan{ 0, 0 };
    int m_wheel = 0;
    bool m_tracking = false;
    Mode m_mode = Mode::Idle;
    CSize m_startPan{ 0, 0 };
    CPoint m_startPoint{ 0, 0 };
    MOUSEMOVEPOINT m_previous{};
};

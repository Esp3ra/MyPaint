#pragma once

#include "MeasurementManager.h"
#include "PaintCanvas.h"
#include "PaintStyle.h"

constexpr UINT WM_MEASURE_CHANGED = WM_APP + 43;
constexpr UINT WM_MEASURE_EXPORT = WM_APP + 44;

class CMeasurePanel : public CThemedDialog, public CanvasOverlay
{
public:
    bool Initialize(CWnd* parent);
    int ScrollWidth(int height) const;
    bool ScrollAt(const MSG& wheel);
    bool Active() const override { return m_tool != Tool::Off; }
    bool Previewing() const override { return m_points == 1; }
    void Pick(CPoint point) override;
    bool DrawOverlay(Gdiplus::Graphics& g, CSize original, const CRect& image,
        UINT dpi, const CPoint* cursor) const override;
    bool Export(const PaintDocument& document, const CString& path, bool* insufficientSpace = nullptr);
    bool Modified() const { return m_data.Modified(); }
    CString Hint() const;
    LPCTSTR ToolName() const;
    void Deactivate();
    void CancelInput();
    void Reset();

protected:
    void DoDataExchange(CDataExchange* dx) override;
    BOOL OnInitDialog() override;
    void ResizeDynamicLayout() override;
    BOOL PreTranslateMessage(MSG* message) override;
    afx_msg void OnVScroll(UINT code, UINT pos, CScrollBar* bar);
    void OnOK() override;
    void OnCancel() override { CancelInput(); }
    afx_msg void OnReference();
    afx_msg void OnLengthChange();
    afx_msg void OnApply();
    afx_msg void OnCondition();
    afx_msg void OnMeasure();
    afx_msg void OnDelete();
    afx_msg void OnReset();
    afx_msg void OnExport();
    afx_msg void OnResultText(NMHDR* header, LRESULT* result);
    afx_msg void OnSelection(NMHDR* header, LRESULT* result);
    afx_msg void OnResultKey(NMHDR* header, LRESULT* result);
    afx_msg void OnResultDraw(NMHDR* header, LRESULT* result);
    DECLARE_MESSAGE_MAP()

private:
    enum class Tool { Off, Reference, Distance };
    void SetTool(Tool tool);
    bool LengthChanged() const;
    void UpdateControls();
    void RefreshResults(int selection);
    void Notify(bool focusCanvas = false);
    int Selected() const;
    bool ReadMM(int id, double& value);
    bool ReadCondition(Inspection& condition);
    void ScrollTo(int offset);
    void RevealFocus();

    CListCtrl m_results;
    MeasurementManager m_data;
    Tool m_tool = Tool::Off;
    MeasureLine m_draft;
    int m_points = 0;
    CString m_appliedLength;
    bool m_ready = false;
    bool m_refreshing = false;
    int m_contentHeight = 0;
    int m_scroll = 0;
    int m_wheel = 0;
    bool m_arranging = false;
};

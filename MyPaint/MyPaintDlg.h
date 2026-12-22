#pragma once

#include "PaintCanvas.h"
#include "MeasurePanel.h"
#include "PaintStyle.h"

class CMyPaintDlg : public CThemedDialog
{
public:
    explicit CMyPaintDlg(CWnd* parent = nullptr);

protected:
    void DoDataExchange(CDataExchange* dx) override;
    BOOL OnInitDialog() override;
    BOOL PreTranslateMessage(MSG* message) override;
    void OnOK() override {}
    void OnCancel() override;
    afx_msg void OnClose();
    afx_msg void OnButton(UINT id);
    afx_msg void OnHScroll(UINT code, UINT pos, CScrollBar* bar);
    void ResizeDynamicLayout() override;
    afx_msg void OnGetMinMaxInfo(MINMAXINFO* info);
    afx_msg LRESULT OnCanvasChanged(WPARAM, LPARAM);
    afx_msg LRESULT OnMeasureChanged(WPARAM focusCanvas, LPARAM);
    afx_msg LRESULT OnMeasureExport(WPARAM, LPARAM);
    DECLARE_MESSAGE_MAP()

private:
    void UpdateTools();
    void UpdateStatus();
    bool CommitInput();
    enum class SaveMode { Drawing, Measurements };
    bool SaveImage(SaveMode mode = SaveMode::Drawing);
    bool ConfirmChanges();
    void NewImage(bool open);
    void History(bool redo);

    CMeasurePanel m_panel;
    CPaintCanvas m_canvas;
    CSliderCtrl m_width;
    CString m_colorNames[_countof(PaintStyle::Palette)];
    CToolTipCtrl m_paletteTip;
    CSize m_minimum{ 0, 0 };
    COLORREF m_color = PaintStyle::Palette[0];
    bool m_eraser = false;
    bool m_suggestCopy = false;
    bool m_ready = false;
    CString m_name = L"제목 없음";
    CString m_caption, m_status, m_statusTool, m_zoom;
};

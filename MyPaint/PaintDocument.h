#pragma once

#include <afxwin.h>
#include <gdiplus.h>
#include <functional>
#include <memory>
#include <vector>

class PaintDocument
{
public:
    bool New(int width = 1280, int height = 720);
    bool Open(const CString& path);
    bool Save(const CString& path);
    using DrawExtra = std::function<bool(Gdiplus::Graphics&, const CRect&)>;
    bool Export(const CString& path, const DrawExtra& drawExtra) const;
    static bool Supported(const CString& path);

    CSize Size() const { return m_size; }
    bool Modified() const;
    bool CanUndo() const;
    bool CanRedo() const;
    bool Undo();
    bool Redo();

    bool Begin(CPoint at, COLORREF color, int width, bool eraser);
    bool Extend(CPoint to);
    bool Finish();
    void Cancel();
    bool Draw(Gdiplus::Graphics& g, const CRect& rect) const;

private:
    using BitmapPtr = std::unique_ptr<Gdiplus::Bitmap>;
    struct Frame
    {
        BitmapPtr ink;
        bool saved;
    };

    bool Initialize(int width, int height, Gdiplus::Bitmap* image);
    bool Paint(CPoint to, bool dot);

    CSize m_size{ 0, 0 };
    BitmapPtr m_background;
    std::vector<Frame> m_history;
    size_t m_current = 0;
    size_t m_limit = 0;

    // 드래그 중에는 복사본에만 그려 취소 시 이전 상태를 그대로 유지한다.
    BitmapPtr m_pending;
    CPoint m_last{ 0, 0 };
    COLORREF m_color = RGB(0, 0, 0);
    int m_width = 1;
    bool m_eraser = false;
};

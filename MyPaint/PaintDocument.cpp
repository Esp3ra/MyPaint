#include "pch.h"
#include "PaintDocument.h"
#include <algorithm>

using namespace Gdiplus;

namespace
{
    constexpr size_t MaxPixels = 16u * 1024 * 1024;
    constexpr int MaxSide = 16384;
    constexpr size_t HistoryBytes = 128u * 1024 * 1024;

    const GUID* FormatFor(const CString& path)
    {
        const wchar_t* ext = wcsrchr(path.GetString(), L'.');
        if (!ext) return nullptr;
        if (!_wcsicmp(ext, L".png")) return &ImageFormatPNG;
        if (!_wcsicmp(ext, L".bmp")) return &ImageFormatBMP;
        if (!_wcsicmp(ext, L".jpg") || !_wcsicmp(ext, L".jpeg")) return &ImageFormatJPEG;
        return nullptr;
    }

    bool FindEncoder(const GUID& format, CLSID& encoder)
    {
        UINT count = 0, bytes = 0;
        if (GetImageEncodersSize(&count, &bytes) != Ok || !bytes) return false;
        std::vector<BYTE> data(bytes);
        auto codecs = reinterpret_cast<ImageCodecInfo*>(data.data());
        if (GetImageEncoders(count, bytes, codecs) != Ok) return false;
        for (UINT i = 0; i < count; ++i)
        {
            if (IsEqualGUID(codecs[i].FormatID, format))
            {
                encoder = codecs[i].Clsid;
                return true;
            }
        }
        return false;
    }

    bool WriteImage(Bitmap& image, const CString& path, const CLSID& encoder)
    {
        // 같은 폴더에 인코딩이 끝난 뒤에만 대상 파일을 교체한다.
        wchar_t folder[MAX_PATH]{};
        wchar_t* name = nullptr;
        DWORD length = GetFullPathNameW(path, MAX_PATH, folder, &name);
        if (!length || length >= MAX_PATH || !name) return false;
        *name = L'\0';

        DWORD flags = MOVEFILE_WRITE_THROUGH;
        const DWORD attrs = GetFileAttributesW(path);
        if (attrs != INVALID_FILE_ATTRIBUTES)
        {
            if (attrs & (FILE_ATTRIBUTE_DIRECTORY | FILE_ATTRIBUTE_READONLY)) return false;
            flags |= MOVEFILE_REPLACE_EXISTING;
        }
        else if (GetLastError() != ERROR_FILE_NOT_FOUND)
            return false;

        wchar_t temp[MAX_PATH]{};
        if (!GetTempFileNameW(folder, L"mpt", 0, temp)) return false;
        if (image.Save(temp, &encoder) == Ok && MoveFileExW(temp, path, flags)) return true;
        DeleteFileW(temp);
        return false;
    }
}

bool PaintDocument::Supported(const CString& path)
{
    return FormatFor(path) != nullptr;
}

bool PaintDocument::New(int width, int height)
{
    return Initialize(width, height, nullptr);
}

bool PaintDocument::Open(const CString& path)
{
    const GUID* format = FormatFor(path);
    if (!format) return false;
    WIN32_FILE_ATTRIBUTE_DATA file{};
    if (!GetFileAttributesExW(path, GetFileExInfoStandard, &file) ||
        (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) || file.nFileSizeHigh ||
        !file.nFileSizeLow || file.nFileSizeLow > 128u * 1024 * 1024) return false;

    Bitmap image(path.GetString());
    GUID actual{};
    if (image.GetLastStatus() != Ok || image.GetRawFormat(&actual) != Ok ||
        !IsEqualGUID(actual, *format)) return false;
    return Initialize(static_cast<int>(image.GetWidth()), static_cast<int>(image.GetHeight()), &image);
}

bool PaintDocument::Initialize(int width, int height, Bitmap* image)
{
    if (width <= 0 || height <= 0 || width > MaxSide || height > MaxSide) return false;
    const size_t pixels = static_cast<size_t>(width) * height;
    if (pixels > MaxPixels) return false;

    try
    {
        auto background = std::make_unique<Bitmap>(width, height, PixelFormat32bppPARGB);
        auto ink = std::make_unique<Bitmap>(width, height, PixelFormat32bppPARGB);
        if (!background || !ink || background->GetLastStatus() != Ok || ink->GetLastStatus() != Ok)
            return false;
        {
            Graphics base(background.get()), layer(ink.get());
            if (base.Clear(Color(255, 255, 255)) != Ok || layer.Clear(Color(0, 0, 0, 0)) != Ok) return false;
            if (image && base.DrawImage(image, 0, 0, width, height) != Ok) return false;
        }

        // 한 장은 현재 상태, 나머지는 실행 취소와 다시 실행을 위한 기록이다.
        const size_t limit = 1 + (std::min)(size_t(32), HistoryBytes / (pixels * 4));
        std::vector<Frame> history;
        history.reserve(limit);
        history.push_back({ std::move(ink), true });

        Cancel();
        m_background = std::move(background);
        m_history.swap(history);
        m_current = 0;
        m_limit = limit;
        m_size = CSize(width, height);
        return true;
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
    catch (CMemoryException* error)
    {
        error->Delete();
        return false;
    }
}

bool PaintDocument::Save(const CString& path)
{
    if (!Export(path, {})) return false;
    for (auto& frame : m_history) frame.saved = false;
    m_history[m_current].saved = true;
    return true;
}

// 사본 출력은 현재 문서의 저장 여부를 바꾸지 않는다.
bool PaintDocument::Export(const CString& path, const DrawExtra& drawExtra) const
{
    const GUID* format = FormatFor(path);
    if (!format || !m_background || m_pending) return false;
    try
    {
        CLSID encoder{};
        if (!FindEncoder(*format, encoder)) return false;
        Bitmap output(m_size.cx, m_size.cy, PixelFormat32bppRGB);
        if (output.GetLastStatus() != Ok) return false;
        {
            Graphics g(&output);
            const CRect image(CPoint(0, 0), m_size);
            if (!Draw(g, image) || (drawExtra && !drawExtra(g, image))) return false;
        }
        return WriteImage(output, path, encoder);
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
    catch (CMemoryException* error)
    {
        error->Delete();
        return false;
    }
}

bool PaintDocument::Modified() const
{
    return m_pending || (!m_history.empty() && !m_history[m_current].saved);
}

bool PaintDocument::CanUndo() const
{
    return !m_pending && m_current > 0;
}

bool PaintDocument::CanRedo() const
{
    return !m_pending && m_current + 1 < m_history.size();
}

bool PaintDocument::Undo()
{
    if (!CanUndo()) return false;
    --m_current;
    return true;
}

bool PaintDocument::Redo()
{
    if (!CanRedo()) return false;
    ++m_current;
    return true;
}

bool PaintDocument::Begin(CPoint at, COLORREF color, int width, bool eraser)
{
    if (m_pending || !m_background || width < 1 || width > MaxSide)
    {
        Cancel();
        return false;
    }
    try
    {
        m_pending.reset(m_history[m_current].ink->Clone(0, 0, m_size.cx, m_size.cy, PixelFormat32bppPARGB));
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
    catch (CMemoryException* error)
    {
        error->Delete();
        return false;
    }
    m_color = color;
    m_width = width;
    m_eraser = eraser;
    m_last = at;
    if (m_pending && m_pending->GetLastStatus() == Ok && Paint(at, true)) return true;
    Cancel();
    return false;
}

bool PaintDocument::Paint(CPoint to, bool dot)
{
    // 지우개는 잉크를 투명하게 바꾼다. 원본 픽셀은 건드리지 않는다.
    Graphics g(m_pending.get());
    const Color color = m_eraser ? Color(0, 0, 0, 0)
        : Color(GetRValue(m_color), GetGValue(m_color), GetBValue(m_color));
    if (g.SetCompositingMode(m_eraser ? CompositingModeSourceCopy : CompositingModeSourceOver) != Ok ||
        g.SetSmoothingMode(SmoothingModeAntiAlias) != Ok || g.SetPixelOffsetMode(PixelOffsetModeHalf) != Ok)
        return false;
    const REAL x = static_cast<REAL>(to.x) + 0.5f;
    const REAL y = static_cast<REAL>(to.y) + 0.5f;
    const REAL width = static_cast<REAL>(m_width);
    if (dot)
    {
        SolidBrush brush(color);
        return g.FillEllipse(&brush, x - width / 2, y - width / 2, width, width) == Ok;
    }
    Pen pen(color, width);
    if (pen.SetLineCap(LineCapRound, LineCapRound, DashCapRound) != Ok) return false;
    return g.DrawLine(&pen, static_cast<REAL>(m_last.x) + 0.5f,
        static_cast<REAL>(m_last.y) + 0.5f, x, y) == Ok;
}

bool PaintDocument::Extend(CPoint to)
{
    if (!m_pending) return false;
    if (to == m_last) return true;
    if (!Paint(to, false))
    {
        Cancel();
        return false;
    }
    m_last = to;
    return true;
}

bool PaintDocument::Finish()
{
    if (!m_pending) return false;
    m_history.erase(m_history.begin() + m_current + 1, m_history.end());
    if (m_history.size() == m_limit) m_history.erase(m_history.begin());
    m_history.push_back({ std::move(m_pending), false });
    m_current = m_history.size() - 1;
    return true;
}

void PaintDocument::Cancel()
{
    m_pending.reset();
}

bool PaintDocument::Draw(Graphics& g, const CRect& rect) const
{
    if (!m_background || rect.IsRectEmpty()) return false;
    const Rect target(rect.left, rect.top, rect.Width(), rect.Height());
    const auto mode = target.Width < m_size.cx || target.Height < m_size.cy
        ? InterpolationModeHighQualityBilinear : InterpolationModeNearestNeighbor;
    Bitmap* ink = m_pending ? m_pending.get() : m_history[m_current].ink.get();
    ImageAttributes edges;
    const GraphicsState state = g.Save();
    const bool ok = g.SetInterpolationMode(mode) == Ok && g.SetPixelOffsetMode(PixelOffsetModeHalf) == Ok &&
        g.SetCompositingMode(CompositingModeSourceOver) == Ok && edges.SetWrapMode(WrapModeTileFlipXY) == Ok &&
        g.DrawImage(m_background.get(), target, 0, 0, m_size.cx, m_size.cy, UnitPixel, &edges) == Ok &&
        g.DrawImage(ink, target, 0, 0, m_size.cx, m_size.cy, UnitPixel, &edges) == Ok;
    return g.Restore(state) == Ok && ok;
}

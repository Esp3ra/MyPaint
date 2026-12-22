#include "pch.h"
#include "MeasurementRenderer.h"
#include <algorithm>
#include <cmath>
#include <cwchar>
#include <limits>
#include <tuple>

using namespace Gdiplus;

CString MeasurementRenderer::LengthText(double mm)
{
    CString value;
    value.Format(mm > 0 && mm < 0.005 ? L"%.3g" : L"%.2f", mm);
    return value;
}

CString MeasurementRenderer::LengthText(const Measurement& item)
{
    CString text = LengthText(item.mm);
    if (!item.condition.enabled) return text;

    // 판정은 항상 원본 값으로 한다. 표시값이 판정을 다르게 보이게 할 때만 자릿수를 늘린다.
    const Verdict actual = item.Result();
    Measurement displayed = item;
    const bool tiny = item.mm < 0.005;
    constexpr int maxDigits = std::numeric_limits<double>::max_digits10;
    for (int digits = tiny ? 4 : 3; digits <= maxDigits; ++digits)
    {
        displayed.mm = std::wcstod(text.GetString(), nullptr);
        if (displayed.Result() == actual) break;
        // 아주 작은 값도 마지막에는 double을 복원할 수 있는 유효 자릿수로 표시한다.
        text.Format(tiny || digits == maxDigits ? L"%.*g" : L"%.*f", digits, item.mm);
    }
    return text;
}

const wchar_t* MeasurementRenderer::ResultText(Verdict result)
{
    switch (result)
    {
    case Verdict::Pass: return L"PASS";
    case Verdict::Fail: return L"FAIL";
    default: return L"-";
    }
}

namespace
{
    const Color ReferenceColor(40, 150, 255);
    const Color DistanceColor(255, 210, 40);
    const Color PassColor(44, 224, 110);
    const Color FailColor(255, 73, 73);

    REAL Clamp(REAL value, REAL lo, REAL hi)
    {
        return (std::max)(lo, (std::min)(hi, value));
    }

    struct Span
    {
        REAL left, right;
    };

    // 행의 위아래 경계에서 선분을 잘라서, 그 높이에서만 막히는 가로 범위를 구한다.
    // 대각선의 바깥 사각형 전체를 막지 않아 양옆의 공간도 사용할 수 있다.
    struct Segment
    {
        PointF a, b;

        PointF At(REAL t) const
        {
            return PointF(a.X + (b.X - a.X) * t, a.Y + (b.Y - a.Y) * t);
        }

        PointF Nearest(PointF p) const
        {
            const REAL dx = b.X - a.X, dy = b.Y - a.Y;
            const REAL length2 = dx * dx + dy * dy;
            if (length2 == 0) return a;
            return At(Clamp(((p.X - a.X) * dx + (p.Y - a.Y) * dy) / length2, 0, 1));
        }

        // 실제 선과 끝점을 그린 뒤, 지시선을 연결할 수 있는 화면 안의 구간만 남긴다.
        bool ClipTo(const CRect& view)
        {
            REAL begin = 0, end = 1;
            const auto clipAxis = [&](REAL origin, REAL delta, REAL low, REAL high)
            {
                if (delta == 0) return low <= origin && origin <= high;
                REAL first = (low - origin) / delta, last = (high - origin) / delta;
                if (first > last) std::swap(first, last);
                begin = (std::max)(begin, first);
                end = (std::min)(end, last);
                return begin <= end;
            };
            if (!clipAxis(a.X, b.X - a.X, static_cast<REAL>(view.left), static_cast<REAL>(view.right)) ||
                !clipAxis(a.Y, b.Y - a.Y, static_cast<REAL>(view.top), static_cast<REAL>(view.bottom)))
                return false;
            const PointF start = At(begin), finish = At(end);
            a = start;
            b = finish;
            return true;
        }

        bool Across(REAL top, REAL bottom, Span& span) const
        {
            if ((std::max)(a.Y, b.Y) < top || (std::min)(a.Y, b.Y) > bottom) return false;
            if (b.Y == a.Y) span = { a.X, b.X };
            else
            {
                const REAL dy = b.Y - a.Y;
                span = { At(Clamp((top - a.Y) / dy, 0, 1)).X,
                         At(Clamp((bottom - a.Y) / dy, 0, 1)).X };
            }
            if (span.right < span.left) std::swap(span.left, span.right);
            return true;
        }

        bool Hits(const RectF& box, REAL padding) const
        {
            Span span;
            return Across(box.Y - padding, box.GetBottom() + padding, span) &&
                span.left < box.GetRight() + padding && span.right > box.X - padding;
        }
    };

    struct Mark
    {
        Segment line;
        Color color;
        CString text, sizingText;
        bool selected, temporary;
        SizeF size;
        RectF box;
        Segment leader;
        bool connected = false;
    };

    class LabelLayout
    {
    public:
        LabelLayout(std::vector<Mark>& items, const CRect& image, REAL width, REAL em)
            : marks(items), area(image), clearance(std::ceil(width * 2.5f) + 1),
              gap((std::max)(2.f, std::ceil(em / 5))),
              leaderGap(std::ceil((std::max)(1.f, width / 2) / 2 + 1)) {}

        bool Arrange(bool minimumSize)
        {
            if (marks.empty()) return true;
            // 기준선과 원본 목록은 그대로 두고 보이는 측정선만 위치순으로 배치한다.
            order.clear();
            double requiredArea = 0;
            for (const auto& mark : marks)
                if (!mark.text.IsEmpty()) requiredArea += mark.size.Width * mark.size.Height;
            const bool enoughArea = requiredArea <= static_cast<double>(area.Width()) * area.Height();
            if (!enoughArea && !minimumSize) return false;
            for (size_t i = 1; i < marks.size(); ++i)
                if (!marks[i].text.IsEmpty()) order.push_back(&marks[i]);
            std::stable_sort(order.begin(), order.end(), [](const Mark* a, const Mark* b)
            {
                return std::tie(a->line.a.Y, a->line.a.X, a->line.b.Y, a->line.b.X, a->size.Width) <
                       std::tie(b->line.a.Y, b->line.a.X, b->line.b.Y, b->line.b.X, b->size.Width);
            });

            // 최소 글자에서도 막히면 시작 위치를 옮긴다. 많은 선을 그릴 때 재시도 비용을 제한한다.
            constexpr size_t maxStarts = 8;
            const size_t starts = minimumSize && order.size() > 2 ? (std::min)(order.size(), maxStarts) : 1;
            for (size_t start = 0; start < starts; ++start)
            {
                if (start) std::rotate(order.begin(), order.begin() + 1, order.end());
                if (TryOrder(minimumSize)) return true;
                if (!enoughArea || order.size() < 2) return false;
                std::reverse(order.begin(), order.end());
                if (TryOrder(minimumSize)) return true;
                std::reverse(order.begin(), order.end());
            }
            return false;
        }

    private:
        bool TryOrder(bool minimumSize)
        {
            return PlaceAll(nullptr) || ArrangeColumns() || (minimumSize && FillRemaining());
        }

        // 가장 작은 글씨로도 열을 채우지 못하면 남은 항목마다 빈 공간을 다시 찾는다.
        bool FillRemaining()
        {
            auto& reference = marks.front();
            bool complete = reference.text.IsEmpty() || reference.box.Width > 0 || Place(reference);
            for (Mark* mark : order)
                if (mark->box.Width == 0 && !Place(*mark)) complete = false;
            return complete;
        }

        bool PlaceAll(const Span* columns)
        {
            for (auto& mark : marks)
            {
                mark.box = RectF();
                mark.connected = false;
            }
            auto& reference = marks.front();
            if (!columns && !reference.text.IsEmpty() && !Place(reference)) return false;
            for (Mark* mark : order)
                if (!Place(*mark, columns)) return false;
            return !columns || reference.text.IsEmpty() || Place(reference);
        }

        bool ArrangeColumns()
        {
            // 확대해도 지시선이 불필요하게 길어지지 않도록 측정선 묶음 옆을 먼저 쓴다.
            // 기준선은 측정선 묶음의 폭과 관계없으므로 마지막에 따로 배치한다.
            REAL width = 0;
            REAL left = static_cast<REAL>(area.right), right = static_cast<REAL>(area.left);
            for (const Mark* mark : order)
            {
                width = (std::max)(width, mark->size.Width);
                left = (std::min)({ left, mark->line.a.X, mark->line.b.X });
                right = (std::max)({ right, mark->line.a.X, mark->line.b.X });
            }
            if (width == 0 || width > area.Width()) return false;
            const REAL spacing = (std::max)(width / 3, clearance + gap);
            const Span edges{ area.left + width, area.right - width };
            const Span nearby{ (std::max)(edges.left, std::floor(left - spacing)),
                               (std::min)(edges.right, std::ceil(right + spacing)) };
            if ((nearby.left != edges.left || nearby.right != edges.right) && PlaceAll(&nearby))
                return true;
            return PlaceAll(&edges);
        }

        template<class Visitor>
        void VisitGaps(const Mark& mark, REAL y, Visitor available)
        {
            const REAL h = mark.size.Height;
            blocked.clear();
            for (const auto& other : marks)
            {
                if (other.text.IsEmpty() && !other.temporary) continue;
                Block(other.line, y, h, clearance);
                if (&other == &mark || other.box.Width == 0) continue;
                if (other.box.Y < y + h + gap && other.box.GetBottom() > y - gap)
                    blocked.push_back({ other.box.X - gap, other.box.GetRight() + gap });
                if (other.connected) Block(other.leader, y, h, leaderGap);
            }
            std::sort(blocked.begin(), blocked.end(),
                [](Span a, Span b) { return a.left < b.left; });

            // 빈 구간 안에서만 후보를 만든다. 마지막 후보에 겹쳐 그리지 않는다.
            REAL left = static_cast<REAL>(area.left);
            const REAL right = static_cast<REAL>(area.right);
            for (const auto& span : blocked)
            {
                if (span.left >= right) break;
                if (span.left - left >= mark.size.Width) available(left, span.left);
                left = (std::max)(left, span.right);
            }
            if (right - left >= mark.size.Width) available(left, right);
        }

        bool Place(Mark& mark, const Span* columns = nullptr)
        {
            const REAL w = mark.size.Width, h = mark.size.Height;
            const REAL top = static_cast<REAL>(area.top), bottom = area.bottom - h;
            if (w > area.Width() || bottom < top) return false;

            const PointF mid = mark.line.At(0.5f);
            const REAL idealX = mid.X - w / 2;
            constexpr REAL centerWeight = 0.25f;
            REAL best = (std::numeric_limits<REAL>::max)();
            const auto consider = [&](REAL left, REAL y)
            {
                const RectF box(left, y, w, h);
                const PointF center(left + w / 2, y + h / 2);
                PointF foot = mark.line.Nearest(center);
                PointF tip(Clamp(foot.X, left, left + w), Clamp(foot.Y, y, y + h));
                if (columns)
                {
                    // 열 안쪽 변의 중앙으로 연결한다. 긴 선은 열과 중점 사이에서 갈라진다.
                    const bool onLeft = left == columns->left - w;
                    tip = PointF(onLeft ? left + w : left, center.Y);
                    if (onLeft ? foot.X <= tip.X : foot.X >= tip.X)
                    {
                        if (onLeft ? mid.X <= tip.X : mid.X >= tip.X) return;
                        const REAL edge = (tip.X - mark.line.a.X) / (mark.line.b.X - mark.line.a.X);
                        foot = mark.line.At((edge + 0.5f) / 2);
                    }
                }
                const REAL distance = std::hypot(tip.X - foot.X, tip.Y - foot.Y);
                const REAL offset = std::hypot(center.X - mid.X, center.Y - mid.Y);
                // 지시선 길이와 측정선 중앙에서 벗어난 거리의 가중합으로 비교한다.
                const REAL score = distance + offset * centerWeight;
                if (score >= best) return;

                const Segment leader{ foot, tip };
                const bool connect = columns || distance > clearance + 1 ||
                    std::abs(center.X - mid.X) > w / 2 || std::abs(center.Y - mid.Y) > h;
                if (connect)
                {
                    for (const auto& other : marks)
                        if (&other != &mark && other.box.Width > 0 && leader.Hits(other.box, leaderGap)) return;
                }
                best = score;
                mark.box = box;
                mark.leader = leader;
                mark.connected = connect;
            };

            const auto row = [&](REAL y)
            {
                y = Clamp(std::round(y), top, bottom);
                VisitGaps(mark, y, [&](REAL left, REAL right)
                {
                    if (columns)
                    {
                        const REAL a = columns->left - w, b = columns->right;
                        if (left <= a && a + w <= right) consider(a, y);
                        if (left <= b && b + w <= right) consider(b, y);
                        return;
                    }
                    const REAL x = Clamp(std::round(idealX), left, right - w);
                    consider(x, y);
                    if (left != x) consider(left, y);
                    if (right - w != x) consider(right - w, y);
                });
            };

            // 한 점에 몰린 지시선이 안쪽 치수에 막히면 양옆 열에 다시 정렬한다.
            if (columns)
            {
                const REAL pitch = h + gap;
                const REAL start = top + std::floor(std::fmod(bottom - top, pitch) / 2);
                const REAL target = mid.Y - h / 2;
                REAL up = start + std::floor((target - start) / pitch) * pitch;
                REAL down = up + pitch;
                while (up >= start || down <= bottom)
                {
                    if (up >= start) row(up);
                    if (down <= bottom) row(down);
                    up -= pitch;
                    down += pitch;
                    if ((std::min)(target - up, down - target) * centerWeight > best) break;
                }
                return mark.box.Width > 0;
            }

            // 중점 옆, 위, 아래에서 시작해 이미지의 끝까지 탐색한다.
            row(mid.Y - h / 2);
            REAL up = std::floor(mid.Y - h - clearance - 1);
            REAL down = std::ceil(mid.Y + clearance + 1);
            for (;;)
            {
                if (up > top - h - gap) row(up);
                if (down < bottom + h + gap) row(down);
                if (up <= top && down >= bottom) break;
                up -= h + gap;
                down += h + gap;
                if ((down - mid.Y) * centerWeight > best) break;
            }
            return mark.box.Width > 0;
        }

        void Block(const Segment& line, REAL y, REAL height, REAL padding)
        {
            Span span;
            if (line.Across(y - padding, y + height + padding, span))
                blocked.push_back({ std::floor(span.left - padding), std::ceil(span.right + padding) });
        }

        std::vector<Mark>& marks;
        std::vector<Mark*> order;
        CRect area;
        REAL clearance, gap, leaderGap;
        std::vector<Span> blocked;
    };

    class Painter
    {
    public:
        Painter(Graphics& g, CSize size, const CRect& target, REAL em)
            : graphics(g), original(size), image(target), unit(em),
              width((std::max)(1.f, unit / 7)) {}

        void Add(const MeasureLine& line, Color color, const CString& text,
            bool selected = false, bool temporary = false, const CString& sizingText = CString())
        {
            marks.push_back({ { Map(line.from), Map(line.to) }, color, text,
                sizingText.IsEmpty() ? text : sizingText, selected, temporary });
        }

        bool Draw(bool screen, bool* insufficientSpace)
        {
            // 선택한 선과 미확정 선을 위에 그려도 치수 배치 순서는 바꾸지 않는다.
            for (bool highlight : { false, true })
                for (const auto& mark : marks)
                    if (!mark.temporary && mark.selected == highlight && !DrawLine(mark)) return false;
            if (!marks.empty() && marks.back().temporary && !DrawLine(marks.back())) return false;

            // 확대·이동 시 화면 밖의 측정선은 현재 화면의 치수 배치에 관여하지 않는다.
            CRect area = image;
            if (screen)
            {
                Rect clip;
                if (graphics.GetVisibleClipBounds(&clip) != Ok) return false;
                const CRect view(clip.X, clip.Y, clip.GetRight(), clip.GetBottom());
                if (!area.IntersectRect(image, view)) return true;
                if (area != image)
                {
                    for (auto& mark : marks)
                        if (!mark.line.ClipTo(area)) mark.text.Empty();
                }
            }

            // 좁은 이미지에서는 모든 치수를 같은 비율로 줄여 다시 배치한다.
            constexpr REAL minimumEm = 6.f;
            REAL em = unit;
            for (;;)
            {
                Font font(FontFamily::GenericSansSerif(), em, FontStyleRegular, UnitPixel);
                const REAL pad = std::ceil(em / 4);
                LabelLayout layout(marks, area, width, em);
                for (auto& mark : marks)
                {
                    if (mark.text.IsEmpty()) continue;
                    RectF bounds;
                    if (graphics.MeasureString(mark.sizingText, -1, &font, PointF(0, 0), &bounds) != Ok) return false;
                    mark.size = SizeF(std::ceil(bounds.Width) + 2 * pad, std::ceil(bounds.Height));
                }
                const bool fits = layout.Arrange(em <= minimumEm);
                if (fits || em <= minimumEm)
                {
                    if (!fits && insufficientSpace) *insufficientSpace = true;
                    if (!fits && !screen) return false;
                    for (const auto& mark : marks)
                        if (mark.box.Width > 0 && mark.connected && !DrawLeader(mark)) return false;
                    for (const auto& mark : marks)
                        if (mark.box.Width > 0 && !DrawLabel(mark, font, pad)) return false;
                    return true;
                }
                em = (std::max)(minimumEm, std::floor(em * 0.85f));
            }
        }

    private:
        PointF Map(CPoint p) const
        {
            return PointF(static_cast<REAL>(image.left + (p.x + 0.5) * image.Width() / original.cx),
                          static_cast<REAL>(image.top + (p.y + 0.5) * image.Height() / original.cy));
        }

        bool DrawLine(const Mark& mark)
        {
            const PointF a = mark.line.a, b = mark.line.b;
            const Color color = mark.color;
            const bool selected = mark.selected, temporary = mark.temporary;
            const Color edge = selected ? Color::White : Color::Black;
            const REAL radius = width * (selected ? 2.f : 1.5f);
            Pen outline(edge, width * (selected ? 3.f : 2.f)), stroke(color, width);
            if (temporary && (outline.SetDashStyle(DashStyleDash) != Ok ||
                stroke.SetDashStyle(DashStyleDash) != Ok)) return false;
            if ((a.X != b.X || a.Y != b.Y) && (graphics.DrawLine(&outline, a, b) != Ok ||
                graphics.DrawLine(&stroke, a, b) != Ok)) return false;
            SolidBrush fill(color);
            Pen border(edge, width / 2);
            for (const PointF& p : { a, b })
            {
                const RectF dot(p.X - radius, p.Y - radius, 2 * radius, 2 * radius);
                if (graphics.FillEllipse(&fill, dot) != Ok ||
                    graphics.DrawEllipse(&border, dot) != Ok) return false;
            }
            return true;
        }

        bool DrawLeader(const Mark& mark)
        {
            const REAL thickness = (std::max)(1.f, width / 2);
            Pen border(Color(208, 12, 12, 12), thickness + 1.5f);
            Pen stroke(mark.color, thickness);
            const Segment& leader = mark.leader;
            return graphics.DrawLine(&border, leader.a, leader.b) == Ok &&
                   graphics.DrawLine(&stroke, leader.a, leader.b) == Ok;
        }

        bool DrawLabel(const Mark& mark, const Font& font, REAL pad)
        {
            SolidBrush background(Color(232, 12, 12, 12)), ink(mark.color);
            const PointF pos(mark.box.X + pad, mark.box.Y);
            return graphics.FillRectangle(&background, mark.box) == Ok &&
                graphics.DrawString(mark.text, -1, &font, pos, &ink) == Ok;
        }

        Graphics& graphics;
        CSize original;
        CRect image;
        REAL unit, width;
        std::vector<Mark> marks;
    };
}

bool MeasurementRenderer::Draw(Graphics& graphics, const MeasurementManager& data,
    CSize original, const CRect& image, UINT dpi, const MeasurePreview* preview, bool* insufficientSpace)
{
    if (insufficientSpace) *insufficientSpace = false;
    if (!data.Calibrated() && !(preview && preview->showLine)) return true;
    if (original.cx <= 0 || original.cy <= 0 || image.IsRectEmpty()) return false;

    // 화면의 글자 크기는 DPI, 내보내는 글자 크기는 원본 해상도를 기준으로 한다.
    const REAL side = static_cast<REAL>((std::min)(original.cx, original.cy));
    const REAL em = preview ? 14.f * dpi / 96.f : Clamp(side / 48.f, 7.f, 96.f);
    if (graphics.SetPageUnit(UnitPixel) != Ok || graphics.SetSmoothingMode(SmoothingModeAntiAlias) != Ok ||
        graphics.SetClip(Rect(image.left, image.top, image.Width(), image.Height()), CombineModeIntersect) != Ok)
        return false;
    try
    {
        Painter painter(graphics, original, image, em);
        if (data.Calibrated())
        {
            const CString text = L"기준 " + LengthText(data.ReferenceMM()) + L" mm";
            painter.Add(data.Reference(), ReferenceColor, text);
        }
        const auto& items = data.Items();
        const int selected = preview ? preview->selected : -1;
        for (size_t i = 0; i < items.size(); ++i)
        {
            const auto& item = items[i];
            const Verdict result = item.Result();
            const Color color = result == Verdict::Pass ? PassColor :
                                result == Verdict::Fail ? FailColor : DistanceColor;
            CString value = LengthText(item) + L" mm";
            if (result != Verdict::None)
            {
                value += L"  ";
                value += ResultText(result);
            }
            // 번호가 두 자리 이상이어도 등록 순서에 따라 같은 치수의 폭이 달라지지 않게 한다.
            CString text, sizingText;
            text.Format(L"#%u  %s", item.number, value.GetString());
            sizingText.Format(L"#%u  %s", items.back().number, value.GetString());
            painter.Add(item.line, color, text, selected >= 0 && i == static_cast<size_t>(selected),
                false, sizingText);
        }

        if (preview && preview->showLine)
        {
            const auto& line = preview->line;
            CString text;
            if (line.from != line.to)
            {
                if (preview->reference) text.Format(L"%.2f px", line.Pixels());
                else text = LengthText(data.Length(line)) + L" mm";
            }
            painter.Add(line, preview->reference ? ReferenceColor : DistanceColor, text, false, true);
        }
        return painter.Draw(preview != nullptr, insufficientSpace);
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

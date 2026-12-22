#include "pch.h"
#include "MeasurementManager.h"
#include <algorithm>
#include <cmath>
#include <limits>
#include <new>

double MeasureLine::Pixels() const
{
    return std::hypot(static_cast<double>(to.x) - from.x, static_cast<double>(to.y) - from.y);
}

Verdict Measurement::Result() const
{
    if (!condition.enabled) return Verdict::None;
    // 화면 표시용 반올림은 판정에 쓰지 않는다. 경계에서의 부동소수점 오차만 보정한다.
    const double magnitude = (std::max)(mm, condition.target);
    const double roundoff = 4 * std::numeric_limits<double>::epsilon() * magnitude;
    return std::abs(mm - condition.target) <= condition.tolerance + roundoff
        ? Verdict::Pass : Verdict::Fail;
}

bool MeasurementManager::ParseMM(CString text, bool allowZero, double& value)
{
    text.Trim();
    // 소수점 하나와 십진 숫자만 허용한다. 지역 설정이나 부분 변환의 영향을 받지 않는다.
    bool decimal = false;
    int digits = 0;
    double integer = 0, divisor = 1;
    for (int i = 0; i < text.GetLength(); ++i)
    {
        const wchar_t ch = text[i];
        if (ch == L'.' && !decimal)
        {
            decimal = true;
            continue;
        }
        if (ch < L'0' || ch > L'9') return false;
        if (++digits > std::numeric_limits<double>::digits10) return false;
        integer = integer * 10 + (ch - L'0');
        if (decimal) divisor *= 10;
    }
    if (!digits || (!allowZero && integer == 0)) return false;
    value = integer / divisor;
    return true;
}

bool MeasurementManager::Calibrate(const MeasureLine& reference, double mm)
{
    const double pixels = reference.Pixels();
    if (pixels == 0 || !std::isfinite(mm) || mm <= 0) return false;
    const double scale = mm / pixels;
    if (!std::isfinite(scale) || scale <= 0) return false;
    if (m_reference.from == reference.from && m_reference.to == reference.to &&
        m_referenceMM == mm) return true;

    m_reference = reference;
    m_referenceMM = mm;
    m_scale = scale;
    // 기준만 바꾸고 각 측정 시점의 목표와 허용오차는 유지한다.
    for (auto& item : m_items) item.mm = Length(item.line);
    m_modified = true;
    return true;
}

bool MeasurementManager::Add(const MeasureLine& line, const Inspection& condition)
{
    if (!Calibrated() || line.from == line.to || !m_nextNumber) return false;
    if (condition.enabled && (!std::isfinite(condition.target) || condition.target <= 0 ||
        !std::isfinite(condition.tolerance) || condition.tolerance < 0)) return false;
    const double mm = Length(line);
    if (!std::isfinite(mm) || mm <= 0) return false;
    try
    {
        m_items.push_back({ m_nextNumber, line, condition, mm });
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
    ++m_nextNumber;
    m_modified = true;
    return true;
}

void MeasurementManager::Remove(size_t index)
{
    if (index >= m_items.size()) return;
    m_items.erase(m_items.begin() + index);
    m_modified = true;
}

void MeasurementManager::Reset()
{
    *this = MeasurementManager{};
}

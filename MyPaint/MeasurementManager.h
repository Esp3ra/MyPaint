#pragma once

#include <afxwin.h>
#include <vector>

// 모든 점은 확대율과 관계없이 원본 이미지의 픽셀 좌표로 보관한다.
struct MeasureLine
{
    CPoint from{ 0, 0 };
    CPoint to{ 0, 0 };
    double Pixels() const;
};

struct Inspection
{
    bool enabled = false;
    double target = 0;
    double tolerance = 0;
};

enum class Verdict { None, Pass, Fail };

struct Measurement
{
    unsigned int number;
    MeasureLine line;
    Inspection condition;
    double mm;
    Verdict Result() const;
};

class MeasurementManager
{
public:
    static bool ParseMM(CString text, bool allowZero, double& value);
    bool Calibrate(const MeasureLine& reference, double mm);
    bool Add(const MeasureLine& line, const Inspection& condition);
    void Remove(size_t index);
    void Reset();

    bool Calibrated() const { return m_scale > 0; }
    const MeasureLine& Reference() const { return m_reference; }
    double ReferenceMM() const { return m_referenceMM; }
    double Scale() const { return m_scale; }
    double Length(const MeasureLine& line) const { return line.Pixels() * m_scale; }
    const std::vector<Measurement>& Items() const { return m_items; }
    bool Modified() const { return m_modified; }
    void MarkExported() { m_modified = false; }

private:
    MeasureLine m_reference;
    double m_referenceMM = 0;
    double m_scale = 0;
    std::vector<Measurement> m_items;
    unsigned int m_nextNumber = 1;
    bool m_modified = false;
};

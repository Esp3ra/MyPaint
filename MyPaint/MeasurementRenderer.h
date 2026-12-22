#pragma once

#include "MeasurementManager.h"
#include <gdiplus.h>

// 화면의 선택 강조와 미확정 선은 파일로 내보내지 않는다.
struct MeasurePreview
{
    int selected = -1;
    bool showLine = false;
    bool reference = false;
    MeasureLine line;
};

namespace MeasurementRenderer
{
    CString LengthText(double mm);
    CString LengthText(const Measurement& item);
    const wchar_t* ResultText(Verdict result);
    // 공간이 부족한 화면에는 배치된 치수만 표시하고, 불완전한 사본의 저장은 중단한다.
    bool Draw(Gdiplus::Graphics& graphics, const MeasurementManager& data,
        CSize original, const CRect& image, UINT dpi, const MeasurePreview* preview,
        bool* insufficientSpace = nullptr);
}

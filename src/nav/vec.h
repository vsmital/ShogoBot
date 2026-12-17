// The LithTech vector and rotation shapes OpenBlood2's navigation code uses (DVector, DRotation).
#pragma once

struct DVector
{
    float x = 0, y = 0, z = 0;
};
struct DRotation
{
    DVector m_Vec{};
    float m_Spin = 1;
};
using HOBJECT = struct HOBJECT_ *;

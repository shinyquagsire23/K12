#ifndef MATRIX_H
#define MATRIX_H

// idiom-exempt: canonical
#include "Quaternion.h"
#include "Vector.h"

// The engine's 3x3 rotation matrix, nine floats, row-major.
class Matrix {
public:
    // The nine elements as scalar fields (the original's in-memory type: a by-value Matrix the engine indexes stays
    // out of the stack protector's array class, Inverse), and the indexed view the engine reads them through.
    union {
        struct {
            float m_f00, m_f01, m_f02, m_f10, m_f11, m_f12, m_f20, m_f21, m_f22;
        } m_elements;
        float m_f[9];
    };

    Matrix()
    {
        *this = Matrix(Vector(1.0f, 0.0f, 0.0f), Vector(0.0f, 1.0f, 0.0f), Vector(0.0f, 0.0f, 1.0f));
    }

    Matrix(Vector a, Vector b, Vector c)
    {
        m_f[0] = a.x; m_f[1] = a.y; m_f[2] = a.z;
        m_f[3] = b.x; m_f[4] = b.y; m_f[5] = b.z;
        m_f[6] = c.x; m_f[7] = c.y; m_f[8] = c.z;
    }

    Vector* Rows() { return reinterpret_cast<Vector*>(m_f); }  // raw-offset: the nine floats as three Vector rows
    const Vector* Rows() const { return reinterpret_cast<const Vector*>(m_f); }  // raw-offset: as above

    Quaternion getquaternion() const;
};

Vector operator*(Matrix const& m, Vector const& v);

Matrix Transpose(const Matrix& m);

// Quaternion to rotation matrix, row-vector convention.
inline Matrix Quaternion::getmatrix() const { return Matrix(xdir(), ydir(), zdir()); }

#endif

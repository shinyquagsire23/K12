#ifndef MATRIX_H
#define MATRIX_H

// idiom-exempt: canonical
#include "Quaternion.h"
#include "Vector.h"

// The engine's 3x3 rotation matrix, three row vectors.
class Matrix {
public:
    Vector m_vX;
    Vector m_vY;
    Vector m_vZ;

    Matrix()
    {
        m_vX = Vector(1.0f, 0.0f, 0.0f);
        m_vY = Vector(0.0f, 1.0f, 0.0f);
        m_vZ = Vector(0.0f, 0.0f, 1.0f);
    }

    Matrix(Vector a, Vector b, Vector c)
    {
        m_vX = a;
        m_vY = b;
        m_vZ = c;
    }

    // Element nRow * 3 + nColumn, for the loops that compute their index.
    float* Elements() { return reinterpret_cast<float*>(this); }  // raw-offset: the three rows as nine floats
    const float* Elements() const { return reinterpret_cast<const float*>(this); }  // raw-offset: as above

    Quaternion getquaternion() const;
};

Vector operator*(Matrix const& m, Vector const& v);

Matrix Transpose(const Matrix& m);

// Quaternion to rotation matrix, row-vector convention.
inline Matrix Quaternion::getmatrix() const { return Matrix(xdir(), ydir(), zdir()); }

#endif

#include "resbmp.h"
#include <stddef.h>

// The BMP file header and its "BM" tag, the info header that follows it (the colour table comes
// next), and a 4-bit pixel's half of its byte.
enum {
    BMP_FILE_TYPE = 0x4d42,
    BMP_FILE_HEADER_SIZE = 14,
    BMP_INFO_HEADER_SIZE = 40,
    LOW_NIBBLE = 0xf,
};

CResBmp::CResBmp()
{
    m_nColorCount = 0;
    m_nStride = 0;
    m_pImageData = 0;
    m_pFileHeader = 0;
    m_pInfoHeader = 0;
    m_pColorTable = 0;
    m_bLoaded = 0;
}

// Same body as the default constructor; the argument is ignored.
CResBmp::CResBmp(unsigned int)
{
    m_nColorCount = 0;
    m_nStride = 0;
    m_pImageData = 0;
    m_pFileHeader = 0;
    m_pInfoHeader = 0;
    m_pColorTable = 0;
    m_bLoaded = 0;
}

CResBmp::~CResBmp()
{
}

int CResBmp::GetBitDepth()
{
    if (!m_bLoaded)
        return -1;
    return m_pInfoHeader->m_biBitCount;
}

int CResBmp::GetColorCount()
{
    if (!m_bLoaded)
        return -1;
    m_nColorCount = 0;
    return 0;
}

void* CResBmp::GetColorTable()
{
    return m_pColorTable;
}

void* CResBmp::GetImageData()
{
    if (!m_bLoaded)
        return 0;
    return m_pImageData;
}

void CResBmp::GetImageDimensions(int& rWidth, int& rHeight)
{
    if (m_bLoaded) {
        BitmapInfoHeader* h = m_pInfoHeader;
        rWidth = h->m_biWidth;
        rHeight = h->m_biHeight;
    } else {
        rWidth = 0;
        rHeight = 0;
    }
}

// Reads one pixel through the palette at 4- or 8-bit depth, or as a straight word at 24-bit. An
// out-of-range coordinate on the palette path is not an error: it yields colour-table entry 0 and
// still reports success.
int CResBmp::GetPixelColor(int x, int y, tagRGBQUAD& rQuad)
{
    if (!m_bLoaded)
        return 0;

    BitmapInfoHeader* pInfo = m_pInfoHeader;
    int nBitCount = pInfo->m_biBitCount;

    switch (nBitCount)
    {
    case 4:
    case 8:
    {
        tagRGBQUAD* paColorTable = static_cast<tagRGBQUAD*>(m_pColorTable);
        rQuad = paColorTable[GetPixelValue(x, y)];
        return 1;
    }
    case 24:
    {
        unsigned char* pPixels = static_cast<unsigned char*>(m_pImageData);
        int nRow = pInfo->m_biHeight - 1 - y;
        rQuad = *reinterpret_cast<tagRGBQUAD*>(pPixels + (nRow * m_nStride * 4 + x * 3));
        return 1;
    }
    }
    return 0;
}

// The paletted index behind GetPixelColor; 4-bit pixels are packed two per byte, high nibble first.
unsigned char CResBmp::GetPixelValue(int x, int y)
{
    unsigned char nValue = 0;
    unsigned char* pPixels;
    int nRow;
    unsigned char nByte;
    if (m_bLoaded)
    {
        BitmapInfoHeader* pHeader = m_pInfoHeader;
        if (x < pHeader->m_biWidth && x >= 0)
        {
            int nHeight = pHeader->m_biHeight;
            if (y >= 0 && y < nHeight)
            {
                switch (pHeader->m_biBitCount)
                {
                case 8:
                {
                    pPixels = static_cast<unsigned char*>(m_pImageData);
                    nRow = nHeight - 1 - y;
                    return pPixels[nRow * m_nStride * 4 + x];
                }
                case 4:
                {
                    pPixels = static_cast<unsigned char*>(m_pImageData);
                    nRow = nHeight - 1 - y;
                    nByte = pPixels[nRow * m_nStride * 4 + (x >> 1)];
                    if ((x & 1) == 0)
                        nValue = nByte >> 4;
                    else
                        nValue = nByte & LOW_NIBBLE;
                    break;
                }
                default:
                    return 0;
                }
            }
        }
    }
    return nValue;
}

int CResBmp::IsLoaded()
{
    return m_bLoaded;
}

int CResBmp::OnResourceFreed()
{
    m_nColorCount = 0;
    m_nStride = 0;
    m_pImageData = 0;
    m_pFileHeader = 0;
    m_pInfoHeader = 0;
    m_pColorTable = 0;
    m_bLoaded = 0;
    return 1;
}

// Parses the file: keeps the raw buffer, points the info header past the file header, then
// dispatches on the bit count. 24-bit has no palette; 4- and 8-bit publish one. Every arm records
// the image offset and a row stride rounded up to whole dwords.
int CResBmp::OnResourceServiced()
{
    if (m_bLoaded)
        return 1;
    unsigned char* pData = static_cast<unsigned char*>(m_pFileData);
    if (pData == 0)
        return 0;
    m_pFileHeader = pData;
    if (reinterpret_cast<BitmapFileHeader*>(pData)->m_bfType != BMP_FILE_TYPE) {
        m_pFileHeader = 0;
        return 0;
    }
    BitmapInfoHeader* pInfoHeader = reinterpret_cast<BitmapInfoHeader*>(pData + BMP_FILE_HEADER_SIZE);
    m_pInfoHeader = pInfoHeader;
    if (pInfoHeader->m_biCompression != 0)
        return 0;

    switch (pInfoHeader->m_biBitCount) {
    case 4:
        m_nColorCount = pInfoHeader->m_biClrUsed;
        m_pColorTable = pData + BMP_FILE_HEADER_SIZE + BMP_INFO_HEADER_SIZE;
        m_pImageData = pData + reinterpret_cast<BitmapFileHeader*>(pData)->m_bfOffBits;
        m_nStride = pInfoHeader->m_biWidth / 8;
        if (pInfoHeader->m_biWidth % 8)
            m_nStride++;
        break;
    case 8:
        m_nColorCount = pInfoHeader->m_biClrUsed;
        m_pColorTable = pData + BMP_FILE_HEADER_SIZE + BMP_INFO_HEADER_SIZE;
        m_pImageData = pData + reinterpret_cast<BitmapFileHeader*>(pData)->m_bfOffBits;
        m_nStride = pInfoHeader->m_biWidth / 4;
        if (pInfoHeader->m_biWidth % 4)
            m_nStride++;
        break;
    case 24:
        m_pColorTable = 0;
        m_nColorCount = -1;
        m_pImageData = pData + reinterpret_cast<BitmapFileHeader*>(pData)->m_bfOffBits;
        m_nStride = (pInfoHeader->m_biWidth * 3) / 4;
        if ((pInfoHeader->m_biWidth * 3) % 4)
            m_nStride++;
        break;
    default:
        m_pFileHeader = 0;
        m_pInfoHeader = 0;
        return 0;
    }
    m_bLoaded = 1;
    return 1;
}

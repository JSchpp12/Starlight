#pragma once

#include <cassert>

namespace star
{
class Color
{
  public:
    Color() = default;
    Color(unsigned char r, unsigned char g, unsigned char b) : m_rr(r / 255.0f), m_rg(g / 255.0f), m_rb(b / 255.0f), m_ra(1.0f)
    {
        assert(verify() && "Overflow of color channels!");
    };
    Color(unsigned char r, unsigned char g, unsigned char b, unsigned char a)
        : m_rr(r / 255.0f), m_rg(g / 255.0f), m_rb(b / 255.0f), m_ra(a / 255.0f) {};
    Color(float r, float g, float b, float a) : m_rr(r), m_rg(g), m_rb(b), m_ra(a)
    {
        assert(verify() && "Overflow of color channels!");
    };

    void setR(const float &r)
    {
        if (r <= 1.0f)
            this->m_rr = r;
        else
            this->m_rr = 1.0f;
    }
    void setG(const float &g)
    {
        if (g <= 1.0f)
            this->m_rg = g;
        else
            this->m_rg = 1.0;
    }
    void setB(const float &b)
    {
        if (b <= 1.0f)
            this->m_rb = b;
        else
            this->m_rb = 1.0;
    }
    void setA(const float &a)
    {
        if (a <= 1.0f)
            this->m_ra = a;
        else
            this->m_ra = 1.0;
    }
    float getR() const
    {
        return m_rr;
    }
    float getG() const
    {
        return m_rg;
    }
    float getB() const
    {
        return m_rb;
    }
    float getA() const
    {
        return m_ra;
    }

  protected:
    float m_rr = 0.0f, m_rg = 0.0f, m_rb = 0.0f, m_ra = 0.0f;

  private:
    inline bool verify() const
    {
        return this->m_rr <= 1.0f && this->m_rg <= 1.0f && this->m_rb <= 1.0f && this->m_ra <= 1.0f;
    }
};
} // namespace star
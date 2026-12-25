#pragma once
#include <cmath>

namespace YSim
{
	// FIFA regulation pitch dimensions in meters
	constexpr float PitchHalfX   = 52.5f;  // 105m length
	constexpr float PitchHalfY   = 34.0f;  // 68m width
	constexpr float GoalHalfY    = 3.66f;  // 7.32m goal width
	constexpr float GoalHeightZ  = 2.44f;  // 2.44m crossbar height
	constexpr float GoalDepthX   = 2.20f;
	constexpr float BallRadius   = 0.11f;
	constexpr float GravityZ     = 9.81f;
	constexpr float SimFixedDt   = 1.0f / 60.0f;

	struct Vec3
	{
		float X = 0.f, Y = 0.f, Z = 0.f;
		Vec3() = default;
		Vec3(float x, float y, float z) : X(x), Y(y), Z(z) {}
		Vec3 operator+(const Vec3& o) const { return { X + o.X, Y + o.Y, Z + o.Z }; }
		Vec3 operator-(const Vec3& o) const { return { X - o.X, Y - o.Y, Z - o.Z }; }
		Vec3 operator*(float s) const { return { X * s, Y * s, Z * s }; }
		Vec3& operator+=(const Vec3& o) { X += o.X; Y += o.Y; Z += o.Z; return *this; }
		float Len2D() const { return std::sqrt(X * X + Y * Y); }
		float Len() const { return std::sqrt(X * X + Y * Y + Z * Z); }
		Vec3 Norm2D() const
		{
			const float L = Len2D();
			return (L > 1e-4f) ? Vec3(X / L, Y / L, 0.f) : Vec3(1.f, 0.f, 0.f);
		}
		static float Dot2D(const Vec3& a, const Vec3& b) { return a.X * b.X + a.Y * b.Y; }
		static Vec3 Cross(const Vec3& a, const Vec3& b)
		{
			return { a.Y * b.Z - a.Z * b.Y, a.Z * b.X - a.X * b.Z, a.X * b.Y - a.Y * b.X };
		}
	};
}

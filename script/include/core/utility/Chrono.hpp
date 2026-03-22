#pragma once
#include <chrono>

class Chrono
{
private:
	inline static constexpr std::chrono::nanoseconds MaxDeltaClamp = std::chrono::nanoseconds(100'000'000); // 100ms

	inline static std::chrono::steady_clock::time_point prevTime = std::chrono::steady_clock::now();
	inline static std::chrono::nanoseconds deltaTime = std::chrono::nanoseconds(0);

public:
	static void Update()
	{
		auto now = std::chrono::steady_clock::now();
		deltaTime = now - prevTime;
		prevTime = now;

		if (deltaTime > MaxDeltaClamp)
			deltaTime = MaxDeltaClamp;
	}

	static double DeltaTime()  { return std::chrono::duration<double>(deltaTime).count(); }
	static float  DeltaTimef() { return std::chrono::duration<float>(deltaTime).count(); }
};
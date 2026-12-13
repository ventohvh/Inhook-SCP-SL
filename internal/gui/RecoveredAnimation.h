#pragma once
#include <algorithm>
#include <cmath>
namespace recovered_animation {
// Exponential easing preserves timing across render rates.
inline float Approach(float value,bool enabled,float rate,float delta,float speed=1.f){
 const float target=enabled?1.f:0.f;
 value=target+(value-target)*std::exp(-std::max(0.f,rate*speed)*std::max(0.f,delta));
 return std::fabs(target-value)<.001f?target:std::clamp(value,0.f,1.f);
}
}

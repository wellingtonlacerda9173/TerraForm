// Conversões de cor. aces() é a correção de tom da composição (ajuste de Stephen Hill) e
// from_display() é a inversa exata dela: cor escolhida "como deve aparecer na tela" (céu, brilhos)
// atravessa o HDR e a exposição sem mudar.

vec3 to_linear(vec3 c) { return mix(c/12.92, pow((c + 0.055)/1.055, vec3(2.4)), step(0.04045, c)); }
vec3 to_srgb(vec3 c) { return mix(c*12.92, 1.055*pow(c, vec3(1.0/2.4)) - 0.055, step(0.0031308, c)); }
float luminance(vec3 c) { return dot(c, vec3(0.2126, 0.7152, 0.0722)); }

vec3 aces(vec3 c)
{
    const mat3 a = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777);
    const mat3 b = mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602);
    c = a*c;
    c = (c*(c + 0.0245786) - 0.000090537)/(c*(0.983729*c + 0.4329510) + 0.238081);
    return clamp(b*c, 0.0, 1.0);
}

vec3 from_display(vec3 srgb)
{
    const mat3 b_inv = mat3(0.64304, 0.05927, 0.00596, 0.31119, 0.93144, 0.06393, 0.04578, 0.00929, 0.93012);
    const mat3 a_inv = mat3(1.76474, -0.14703, -0.03634, -0.67578, 1.16025, -0.16244, -0.08896, -0.01322, 1.19877);
    vec3 y = min(b_inv*to_linear(srgb), 0.97);      // branco puro exigiria luz infinita
    vec3 q = 1.0 - 0.983729*y, p = 0.4329510*y - 0.0245786;
    return max(a_inv*((p + sqrt(p*p + 4.0*q*(0.238081*y + 0.000090537)))/(2.0*q)), 0.0);
}

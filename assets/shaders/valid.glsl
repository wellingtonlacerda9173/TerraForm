// Contas que no limite dão um valor que não existe (NaN ou infinito). Um único pixel assim no alvo HDR é espalhado
// pelo brilho e volta como um quadrado preto enorme na tela. Todo shader usa estas em vez de refazer a conta.

const float kBrightest = 64000.0;       // o alvo é de meia precisão, que acaba em 65504

// Reflexo de quem olha rente à superfície: 0 de frente, 1 de perfil. Arredondado, o cosseno de dois vetores
// unitários passa de 1, e `pow` de número negativo não existe.
float grazing(float cosine, float power) { return pow(clamp(1.0 - cosine, 0.0, 1.0), power); }

// Vetor unitário, ou `other` quando `v` não aponta para lado nenhum: nulo, inválido ou infinito.
vec3 unit(vec3 v, vec3 other)
{
    float d = dot(v, v);
    return d > 1e-24 && d < 1e30 ? v*inversesqrt(d) : other;
}

// Pelos bits: o compilador da placa supõe que conta nenhuma dá NaN, e pode apagar `isnan` e comparação de floats.
// Um negativo miúdo é arredondamento de conta boa; dali para baixo é conta errada.
bool is_light(vec3 c)
{
    const uvec3 EXPONENT = uvec3(0x7F800000u);
    return all(notEqual(floatBitsToUint(c) & EXPONENT, EXPONENT)) && all(greaterThan(c, vec3(-0.01)));
}

// A luz lida do alvo HDR, ou `other` quando ela não é luz.
vec3 light_or(vec3 c, vec3 other) { return is_light(c) ? clamp(c, 0.0, kBrightest) : other; }

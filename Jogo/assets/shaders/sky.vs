#version 330
// Um triângulo que cobre a tela inteira, no fundo da profundidade: só aparece onde nada opaco foi desenhado.
uniform mat3 uRays;             // colunas: direita e cima até a borda da tela, e frente
out vec3 ray;

void main()
{
    vec2 at = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2)*2.0 - 1.0;
    ray = uRays*vec3(at, 1.0);
    gl_Position = vec4(at, 1.0, 1.0);
}

// O céu das estrelas, comum a sky.fs e sky_soft.fs.

uniform vec2 uStarTurn;         // cosseno e seno do giro

const vec3 POLE = vec3(0.0, 0.5547, -0.83205);

// A direção `d` no céu parado: ele gira em torno de um polo inclinado.
vec3 turned(vec3 d)
{
    return d*uStarTurn.x + cross(POLE, d)*uStarTurn.y + POLE*dot(POLE, d)*(1.0 - uStarTurn.x);
}

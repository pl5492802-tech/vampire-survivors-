#version 450
// Um canto do sprite: posicao em pixels a partir do canto superior esquerdo da tela, e onde fica no atlas.
layout(location = 0) in vec2 a_position;
layout(location = 2) in vec2 a_uv;
layout(location = 0) out vec2 v_uv;
// Pixels para o espaco de recorte: escala em xy, deslocamento em zw.
layout(push_constant) uniform Push { vec4 to_clip; } pc;

void main()
{
	gl_Position = vec4(a_position * pc.to_clip.xy + pc.to_clip.zw, 0.0, 1.0);
	v_uv = a_uv;
}

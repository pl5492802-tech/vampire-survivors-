#version 450
// O atlas vezes a cor (branca = sem mudanca; o alfa faz o sprite piscar quando leva dano).
layout(location = 0) in vec2 v_uv;
layout(location = 0) out vec4 o_color;
layout(set = 0, binding = 0) uniform sampler2D u_atlas;
layout(push_constant) uniform Push { vec4 color; } pc;

void main()
{
	o_color = texture(u_atlas, v_uv) * pc.color;
}

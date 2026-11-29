[vertex]
uniform mat4 u_view;
uniform mat4 u_projection;

attribute vec3 a_position;
attribute vec2 a_texcoords;

varying vec2 v_texcoords;

void main()
{
    v_texcoords = a_texcoords;
    gl_Position = u_projection * mat4(mat3(u_view)) * vec4(a_position, 1.0);
}

[fragment]
uniform sampler2D u_textureMap;
uniform vec4 u_color;

varying vec2 v_texcoords;

void main()
{
    vec4 color = texture2D(u_textureMap, v_texcoords) * u_color;
    gl_FragColor = vec4(color.rgb * color.a, color.a);
}

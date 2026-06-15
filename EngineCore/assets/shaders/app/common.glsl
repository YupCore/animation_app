#define app_uv fragmentUv
#define app_outColor FragColor

uniform vec2 app_texelSize;
uniform vec2 app_resolution;

vec2 app_pixel_coord() {
    return app_uv * app_resolution;
}

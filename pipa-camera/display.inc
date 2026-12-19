// SPDX-License-Identifier: GPL-2.0
#include <epoxy/gl.h>
static GLuint program, texture, vao;
static GLint rotation, marker;
static GLuint shader(GLenum what, const char *src) {
    GLuint id = glCreateShader(what);
    glShaderSource(id, 1, &src, NULL);
    glCompileShader(id);
    GLint ok;
    glGetShaderiv(id, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char msg[1024];
        glGetShaderInfoLog(id, sizeof(msg), NULL, msg);
        g_printerr("%s\n", msg);
    }
    return id;
}
static gboolean display(GtkGLArea *widget, GdkGLContext *ctx, gpointer data) {
    if (gtk_gl_area_get_error(widget)) {
        result = 1;
        gtk_main_quit();
        return FALSE;
    }
    if (!program) {
        if (limit)
            g_printerr("GPU %s\n", glGetString(GL_RENDERER));
        const char *ver = epoxy_is_desktop_gl() ? "#version 330 core\n" : "#version 300 es\n";
        char *vs = g_strconcat(ver,
                               "uniform int turns;out vec2 uv;void main(){vec2 "
                               "p=vec2((gl_VertexID<<1)&2,gl_VertexID&2);uv=vec2(p.x,1.-p.y);"
                               "if(turns==1)uv=vec2(uv.y,1.-uv.x);"
                               "else if(turns==2)uv=1.-uv;"
                               "else if(turns==3)uv=vec2(1.-uv.y,uv.x);gl_"
                               "Position=vec4(2.*p-1.,0.,1.);}",
                               NULL);
        char *fs = g_strconcat(
            ver,
            "precision highp float;in vec2 uv;uniform sampler2D frame;uniform vec3 target;out vec4 "
            "c;void main(){c=vec4(texture(frame,uv).bgr,1.);"
            "vec2 d=abs(uv-target.xy)*vec2(textureSize(frame,0));"
            "float r=max(d.x,d.y);"
            "if(target.z>0. && r>45. && r<49.)c=target.z==2.?vec4(.2,1.,.4,1.):"
            "target.z==1.?vec4(1.,.85,.15,1.):vec4(1.,.4,.1,1.);}",
            NULL);
        GLuint v = shader(GL_VERTEX_SHADER, vs), f = shader(GL_FRAGMENT_SHADER, fs);
        g_free(vs);
        g_free(fs);
        program = glCreateProgram();
        glAttachShader(program, v);
        glAttachShader(program, f);
        glLinkProgram(program);
        glDeleteShader(v);
        glDeleteShader(f);
        GLint ok;
        glGetProgramiv(program, GL_LINK_STATUS, &ok);
        if (!ok) {
            result = 1;
            gtk_main_quit();
            return FALSE;
        }
        marker = glGetUniformLocation(program, "target");
        rotation = glGetUniformLocation(program, "turns");
        glGenVertexArrays(1, &vao);
        glGenTextures(1, &texture);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, texture);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pw, ph, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    int scale = gtk_widget_get_scale_factor(GTK_WIDGET(widget));
    int w = gtk_widget_get_allocated_width(GTK_WIDGET(widget)) * scale,
        h = gtk_widget_get_allocated_height(GTK_WIDGET(widget)) * scale;
    int rw = turns % 2 ? ph : pw, rh = turns % 2 ? pw : ph;
    double s = MIN((double)w / rw, (double)h / rh);
    glClearColor(0, 0, 0, 1);
    glClear(GL_COLOR_BUFFER_BIT);
    glViewport((w - rw * s) / 2, (h - rh * s) / 2, rw * s, rh * s);
    glUseProgram(program);
    glUniform1i(rotation, turns);
    int state = (af.state == AF_SCAN || g_get_monotonic_time() < af.visible_until) ? af.state : 0;
    glUniform3f(marker, (float)af.x / pw, (float)af.y / ph, state);
    glBindVertexArray(vao);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, pw, ph, GL_RGBA, GL_UNSIGNED_BYTE, image);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    if (frames)
        draws++;
    return TRUE;
}

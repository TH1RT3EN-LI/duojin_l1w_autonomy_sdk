from pathlib import Path
import sys

root = Path(__file__).resolve().parents[2]
out = Path(sys.argv[1]).resolve()
out.mkdir(parents=True, exist_ok=True)
s=(root/'mapviewport.cpp').read_text()
start=s.index('const QVector<PawMeshPart> &pawMeshParts()')
pos=s.index('{',start); level=0
for i in range(pos,len(s)):
    if s[i]=='{': level+=1
    elif s[i]=='}':
        level-=1
        if level==0:
            end=i+1; break
replacement='''const QVector<PawMeshPart> &pawMeshParts() {
    static QVector<PawMeshPart> parts = [] {
        QVector<PawMeshPart> result;
        if (qEnvironmentVariableIntValue("PAW_DEPTH")) {
            PawMeshPart a; a.name="SYNTH_A"; a.color=QColor(255,0,0);
            a.vertices={QVector3D(-.7f,-.6f,-.3f),QVector3D(.7f,-.6f,.3f),QVector3D(0,.7f,0)}; a.triangles={{{0,1,2}}};
            PawMeshPart b; b.name="SYNTH_B"; b.color=QColor(0,255,0);
            b.vertices={QVector3D(-.7f,-.6f,.3f),QVector3D(.7f,-.6f,-.3f),QVector3D(0,.7f,0)}; b.triangles={{{0,1,2}}};
            if (qEnvironmentVariableIntValue("PAW_REVERSE")) {result << b << a;} else {result << a << b;}
        } else {
            PawMeshPart a; a.name="SYNTH_A"; a.color=QColor(255,0,0);
            a.vertices={QVector3D(.12f,-.12f,0),QVector3D(.32f,-.12f,0),QVector3D(.22f,.08f,0)}; a.triangles={{{0,1,2}}}; result << a;
        }
        return result;
    }(); return parts;
}'''
fixture = s[:start] + replacement + s[end:]
# Inject a shader failure only into the test copy to exercise the production fallback.
needle = 'addShaderFromSourceCode(QOpenGLShader::Vertex,vertex)'
if fixture.count(needle) != 1:
    raise RuntimeError('Shader injection point changed; update GPU fallback fixture')
fixture = fixture.replace(needle, 'addShaderFromSourceCode(QOpenGLShader::Vertex,qEnvironmentVariableIntValue(\"PAW_SHADER_FAIL\") ? \"invalid shader\" : vertex)')
(out/'mapviewport.cpp').write_text(fixture)
h=(root/'mapviewport.h').read_text().replace('private:', 'public:')
(out/'mapviewport.h').write_text(h)

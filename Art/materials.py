"""Generate the simulator's materials in an Unreal Editor Python commandlet."""

import os

import unreal as u

lib = u.MaterialEditingLibrary
assets = u.EditorAssetLibrary
# Without this Unreal recompiles the whole material after every property change.
QUIET = u.PropertyAccessChangeNotifyMode.NEVER


def material(name, **properties):
    path = "/Game/Materials/" + name
    if assets.does_asset_exist(path):
        mat = assets.load_asset(path)
        lib.delete_all_material_expressions(mat)
    else:
        mat = u.AssetToolsHelpers.get_asset_tools().create_asset(
            name, "/Game/Materials", u.Material, u.MaterialFactoryNew()
        )
    for key, value in properties.items():
        mat.set_editor_property(key, value, QUIET)
    return mat


def node(mat, name, **properties):
    result = lib.create_material_expression(
        mat, getattr(u, "MaterialExpression" + name), -600, 0
    )
    for key, value in properties.items():
        result.set_editor_property(key, value, QUIET)
    return result


def custom(mat, code, inputs, output=u.CustomMaterialOutputType.CMOT_FLOAT4):
    result = node(mat, "Custom", code=code, output_type=output)
    pins = []
    for name in inputs:
        pin = u.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    result.set_editor_property("inputs", pins, QUIET)
    for name, (source, source_pin) in inputs.items():
        assert lib.connect_material_expressions(source, source_pin, result, name), name
    return result


def output(source, pin, prop):
    assert lib.connect_material_property(
        source, pin, getattr(u.MaterialProperty, "MP_" + prop)
    ), prop


def mask(mat, source, channels):
    result = node(mat, "ComponentMask", **{c: c in channels for c in "rgba"})
    assert lib.connect_material_expressions(source, "", result, "")
    return result


def finish(mat):
    # Not compiled here: the first run compiles only the variants it needs, which is far quicker. Run
    # "Tools/unreal.sh shots" afterwards to catch shader errors.
    assert assets.save_loaded_asset(mat, False)


def vector(mat, name):
    return node(mat, "VectorParameter", parameter_name=name, default_value=u.LinearColor(0, 0, 0, 0))


# Ground: noise at every scale from metres to continents, crater and damage colouring, and thin rings for
# the moving fronts. All distances arrive in metres from the simulation.
#   Fronts = blast front, seismic front, observer distance, transient crater diameter
#   Zones  = wood buildings collapse, windows break, foliage burnt, clouds shown (0 or 1)
#   Look   = seafloor (0 or 1), debris front
#   Melt   = glow colour of the crater floor, melt radius
#   East, North, Up = Earth's axes seen from the impact site, for looking up the map
NOISE = """
struct Noise {
 float hash(float3 p) {
  p=frac(p*.1031);
  p+=dot(p,p.zyx+31.32);
  return frac((p.x+p.y)*p.z);
 }
 float at(float3 p) {
  float3 i=floor(p), f=frac(p);
  f=f*f*(3.-2.*f);
  float2 o=float2(0,1);
  return lerp(lerp(lerp(hash(i),hash(i+o.yxx),f.x),lerp(hash(i+o.xyx),hash(i+o.yyx),f.x),f.y),
              lerp(lerp(hash(i+o.xxy),hash(i+o.yxy),f.x),lerp(hash(i+o.xyy),hash(i+o.yyy),f.x),f.y),f.z);
 }
 float ring(float r,float at,float width,float pixel) {
  float w=max(width,pixel*1.3);
  return at>0. ? 1.-smoothstep(w*.5,w*.5+pixel*1.2,abs(r-at)) : 0.;
 }
};
Noise n;
"""
code = NOISE + """
const float R=6371000.;
float3 p=Where/100.;
float3 out3=float3(p.xy,p.z+R);
float r=R*atan2(length(p.xy),out3.z);
float pixel=max(length(fwidth(p))*.6,1e-4);

float grain=0., weight=0., cell=2.;
for(int k=0;k<11;k++) {
 float seen=smoothstep(1.5,6.,cell/pixel)*smoothstep(4000.,300.,cell/pixel);
 if(seen>0.) { grain+=n.at(p/cell+k*17.3)*seen; weight+=seen; }
 cell*=3.7;
}
grain=weight>0. ? grain/weight : .5;

// The real Earth, looked up by latitude and longitude. The scene is left-handed, so +Y is south.
float3 d=normalize(out3);
float3 e=normalize(d.x*East-d.y*North+d.z*Up);
float2 uv=float2(atan2(e.y,e.x)/6.2831853+.5,.5-asin(clamp(e.z,-1.,1.))/3.14159265);
float3 map=Texture2DSampleLevel(Earth,EarthSampler,uv,max(0.,log2(pixel/9784.))).rgb;

float3 near=lerp(float3(.075,.082,.040),float3(.21,.165,.105),smoothstep(.32,.68,grain));
near=lerp(near,lerp(float3(.035,.055,.070),float3(.075,.085,.090),grain),Look.x);
float far=smoothstep(150.,2500.,pixel);
float3 c=lerp(near,map*1.15+.004,far);

// Illustrative weather, swept away by the passing blast.
float3 q=e*7.;
float3 swirl=float3(n.at(q*.8+3.),n.at(q*.8+19.),n.at(q*.8+37.))-.5;
q+=swirl*2.4;
float cloud=.5*n.at(q)+.27*n.at(q*2.3+5.)+.14*n.at(q*5.1+9.)+.09*n.at(q*12.+2.);
cloud=smoothstep(.5,.72,cloud)*far;
cloud*=step(Fronts.x,r);
c=lerp(c,float3(.72,.74,.77),cloud*.9*Zones.w);

// Debris hides the ground once it is a few centimetres deep: thickness = D^4 / (112 r^3), Eq. 47.
float D=Fronts.w;
float glow=0.;
if(D>0.) {
 float3 rock=lerp(float3(.085,.072,.062),float3(.24,.205,.165),grain);
 float x=D/max(r,1.);
 float deep=D*x*x*x/112.;
 float landed=max(step(r,Melt.w),step(r,Look.y));
 c=lerp(c,rock,(1.-exp(-deep/.05))*landed);
 glow=1.-smoothstep(Melt.w*.97,Melt.w,r);
}
// Dry foliage burnt by the fireball, then blast damage tints.
c*=lerp(1.,.42,(1.-smoothstep(Zones.z*.97,Zones.z*1.01,r))*step(1.,Zones.z));
float inWood=(1.-smoothstep(Zones.x*.97,Zones.x*1.01,r))*step(1.,Zones.x);
float inGlass=(1.-smoothstep(Zones.y*.97,Zones.y*1.01,r))*step(1.,Zones.y);
c=lerp(c,c*float3(1.5,.72,.55),inWood*.55);
c=lerp(c,c*float3(1.25,1.1,.72),inGlass*(1.-inWood)*.45);

float3 lines=0.;
lines+=float3(.45,.75,1.)*n.ring(r,Fronts.x,pixel*2.,pixel)*1.2;
lines+=float3(.55,.95,.5)*n.ring(r,Fronts.y,pixel*1.,pixel)*.4;
lines+=float3(1.,.42,.1)*n.ring(r,Fronts.z,pixel*1.,pixel)*.9*step(.5,frac(atan2(p.y,p.x)*19.1));
return Part<.5 ? float4(c,1.) : float4(lines+glow*Melt.rgb*2.2*(.55+.9*grain),1.);
"""


def import_texture(name):
    task = u.AssetImportTask()
    for key, value in {
        "filename": os.path.join(os.path.dirname(os.path.abspath(__file__)), "Source", name + ".jpg"),
        "destination_path": "/Game/Materials",
        "destination_name": "T_" + name,
        "automated": True,
        "replace_existing": True,
        "save": True,
    }.items():
        task.set_editor_property(key, value)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = assets.load_asset("/Game/Materials/T_" + name)
    assert texture, name
    return texture


earth = import_texture("Earth")
ground = material("M_Ground")
where = node(ground, "WorldPosition")
params = {name: (vector(ground, name), "RGBA") for name in ("Fronts", "Zones", "Look", "Melt")}
params |= {name: (vector(ground, name), "RGB") for name in ("East", "North", "Up")}
params["Earth"] = (
    node(ground, "TextureObjectParameter", parameter_name="Earth", texture=earth),
    "",
)
for part, prop in ((0, "BASE_COLOR"), (1, "EMISSIVE_COLOR")):
    shade = custom(
        ground,
        code,
        {"Where": (where, ""), **params, "Part": (node(ground, "Constant", r=part), "")},
    )
    output(mask(ground, shade, "rgb"), "", prop)
output(node(ground, "Constant", r=0.95), "", "ROUGHNESS")
output(node(ground, "Constant", r=0.12), "", "SPECULAR")
finish(ground)

# The asteroid: grey, dusty and mottled.
rock = material("M_Rock")
shade = custom(
    rock,
    NOISE
    + """
float3 p=Where;
float g=.5*n.at(p*3.)+.3*n.at(p*9.)+.2*n.at(p*31.);
return float4(lerp(float3(.10,.092,.082),float3(.36,.34,.31),smoothstep(.25,.75,g)),1.);
""",
    {"Where": (node(rock, "LocalPosition"), "")},
)
output(mask(rock, shade, "rgb"), "", "BASE_COLOR")
output(node(rock, "Constant", r=0.95), "", "ROUGHNESS")
output(node(rock, "Constant", r=0.1), "", "SPECULAR")
finish(rock)

# Stars, on a sphere that follows the camera.
stars = material(
    "M_Stars",
    blend_mode=u.BlendMode.BLEND_ADDITIVE,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=True,
)
shade = custom(
    stars,
    NOISE
    + """
float3 d=-normalize(View)*90.;
float3 id=floor(d);
float pick=n.hash(id+7.);
float size=length(frac(d)-.5-.3*(float3(n.hash(id),n.hash(id+3.),n.hash(id+11.))-.5));
float star=step(.982,pick)*smoothstep(.16,.02,size)*(.15+pow(n.hash(id+23.),6.)*2.5);
return float4(star*Strength*lerp(float3(1.,.86,.7),float3(.75,.85,1.),n.hash(id+31.)),1.);
""",
    {
        "View": (node(stars, "CameraVectorWS"), ""),
        "Strength": (node(stars, "ScalarParameter", parameter_name="Strength", default_value=0), ""),
    },
)
output(mask(stars, shade, "rgb"), "", "EMISSIVE_COLOR")
finish(stars)

# Additive light. Rim = 0 is brightest in the middle (fireballs); Rim = 1 is brightest at the edge (shells).
# Ribbon = 1 takes colour and fade from the vertices instead (the entry trail).
glow = material(
    "M_Glow",
    blend_mode=u.BlendMode.BLEND_ADDITIVE,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=False,
)
glow_vertex = node(glow, "VertexColor")
light = custom(
    glow,
    """
float facing=saturate(abs(dot(normalize(View),normalize(Up))));
float body=pow(facing,1.6);
float shell=pow(1.-facing,3.5)*smoothstep(0.,.06,facing);
// Shells are drawn in air, so they thin out with altitude at the model's 8 km scale height.
float3 p=Where/100.;
float altitude=length(float3(p.xy,p.z+6371000.))-6371000.;
shell*=exp(-max(0.,altitude)/8000.);
float shape=lerp(body,shell,Rim);
return float4(Color.rgb*lerp(shape.xxx,Tint*Fade*9.,Ribbon),1.);
""",
    {
        "View": (node(glow, "CameraVectorWS"), ""),
        "Up": (node(glow, "VertexNormalWS"), ""),
        "Where": (node(glow, "WorldPosition"), ""),
        "Tint": (glow_vertex, ""),
        "Fade": (glow_vertex, "A"),
        "Ribbon": (node(glow, "ScalarParameter", parameter_name="Ribbon", default_value=0), ""),
        "Color": (
            node(glow, "VectorParameter", parameter_name="Color", default_value=u.LinearColor(1, 1, 1, 1)),
            "RGBA",
        ),
        "Rim": (node(glow, "ScalarParameter", parameter_name="Rim", default_value=0), ""),
    },
)
output(mask(glow, light, "rgb"), "", "EMISSIVE_COLOR")
finish(glow)

# Debris sheet. Opacity and glow colour come from the simulation through the vertices; the fine streaks
# are texture only.
dust = material(
    "M_Dust",
    blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=True,
)
vertex = node(dust, "VertexColor")
streaks = custom(
    dust,
    NOISE
    + """
float around=atan2(Where.y,Where.x);
float3 dir=float3(cos(around),sin(around),0.);
float streak=.5*n.at(dir*14.+20.)+.3*n.at(dir*47.+60.)+.2*n.at(dir*140.+150.);
float light=.55+.45*cos(around-Sun);
float3 dusty=lerp(float3(.10,.078,.058),float3(.34,.27,.20),light)*(.7+.6*streak);
return float4(dusty+Hot*(.25+1.3*streak),saturate(Cover*(.7+.6*streak)));
""",
    {
        "Where": (node(dust, "WorldPosition"), ""),
        "Hot": (vertex, ""),
        "Cover": (vertex, "A"),
        "Sun": (node(dust, "Constant", r=-2.79), ""),
    },
)
output(mask(dust, streaks, "rgb"), "", "EMISSIVE_COLOR")
output(mask(dust, streaks, "a"), "", "OPACITY")
finish(dust)

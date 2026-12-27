"""Generate the simulator's materials in an Unreal Editor Python commandlet."""

import os

import unreal as u

lib = u.MaterialEditingLibrary
assets = u.EditorAssetLibrary
# Without this Unreal recompiles the whole material after every property change.
QUIET = u.PropertyAccessChangeNotifyMode.NEVER


def material(name, **properties):
    path = "/Game/Materials/" + name
    # Always a new asset. Unreal finds compiled shaders by an ID that belongs to the asset, so new code in an old
    # asset would keep showing the old shader from the cache.
    if assets.does_asset_exist(path):
        assert assets.delete_asset(path), path
    mat = u.AssetToolsHelpers.get_asset_tools().create_asset(
        name, "/Game/Materials", u.Material, u.MaterialFactoryNew()
    )
    assert mat, path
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
#   Oval   = strength of the blast to the side, behind and ahead of the asteroid's path, and the height it comes from.
#            Nothing at all for a round one. The asteroid travels towards +X.
#   Look   = borders shown (0 or 1), debris front
#   Melt   = glow colour of the crater floor, melt radius
#   East, North, Up = Earth's axes seen from the impact site, for looking up the map
#   Near0 to Near2 = satellite pictures 24, 192 and 1536 km wide around one place, from UImpactImagery
#   Sharp  = how much of each picture to show
#   Waves  = height of the sea above its normal level in metres, over the whole world, from UImpactOcean
#   Tide   = waves shown (0 or 1)
#   SharpAt, SharpEast, SharpNorth = that place in metres, and the pictures' axes, as seen in the scene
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
# SeaColour() in ImpactText.h draws the key to these colours, so change both together.
SEA = """
struct Sea {
 // 0 at 10 cm, 1 at 300 m and more, a third for every factor of ten or so. Negative below the normal level.
 float strength(float metres) { return sign(metres)*saturate(log10(max(abs(metres),.1)/.1)/3.48); }
 float3 colour(float s) {
  return s<0. ? lerp(float3(.01,.10,.34),float3(.015,.01,.07),-s)
              : lerp(lerp(float3(.02,.30,.42),float3(.20,.85,.80),saturate(s*2.)),float3(1.,1.,.94),saturate(s*2.-1.));
 }
};
Sea tide;
"""
code = NOISE + SEA + """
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
float3 map=Texture2DSampleLevel(Earth,EarthSampler,uv,max(0.,log2(pixel/4892.))).rgb;
float finest=4892.;

// Satellite pictures around the place that matters, each laid over the wider one before.
float3 apart=float3(d.xy*R,(d.z-1.)*R)-SharpAt;
float2 at=float2(dot(apart,SharpEast),-dot(apart,SharpNorth))/24000.;
float4 s=Texture2DSampleLevel(Near2,Near2Sampler,at/64.+.5,log2(pixel/750.));
float seen=s.a*Sharp.b*(1.-smoothstep(.40,.49,max(abs(at.x),abs(at.y))/64.));
// They are brighter than the map in places, so give them its colours averaged over 48 km.
float3 match=clamp((Texture2DSampleLevel(Earth,EarthSampler,uv,3.3).rgb+.01)/(Texture2DSampleLevel(Near2,Near2Sampler,at/64.+.5,6.).rgb+.01),.35,1.6);
match=lerp(1.,match,seen);
map=lerp(map,s.rgb*match,seen), finest=lerp(finest,750.,seen);
s=Texture2DSampleLevel(Near1,Near1Sampler,at/8.+.5,log2(pixel/94.));
seen=s.a*Sharp.g*(1.-smoothstep(.40,.49,max(abs(at.x),abs(at.y))/8.));
map=lerp(map,s.rgb*match,seen), finest=lerp(finest,94.,seen);
s=Texture2DSampleLevel(Near0,Near0Sampler,at+.5,log2(pixel/11.7));
seen=s.a*Sharp.r*(1.-smoothstep(.40,.49,max(abs(at.x),abs(at.y))));
map=lerp(map,s.rgb*match,seen), finest=lerp(finest,11.7,seen);

// Below the detail of the pictures, noise stands in for texture.
float far=smoothstep(150.,2500.,pixel);
float3 c=(map*1.15+.004)*lerp(.62+.76*grain,1.,smoothstep(.05*finest,.6*finest,pixel));

// The waves of a tsunami. How high they stand and where they are comes from the simulation. Colours and the light on
// their slopes are drawn, because even a wave of 100 m is far too flat to see from space.
float swell=0.;
if(Tide.x>0.) {
 float2 sea=float2(uv.x,1.-uv.y), cell=float2(1./1152.,1./576.);
 #define SWELL(X,Y) tide.strength(Texture2DSampleLevel(Waves,WavesSampler,sea+float2(X,Y)*cell,0.).r)
 swell=SWELL(0.,0.);
 float slope=SWELL(-1.,0.)-SWELL(1.,0.)+SWELL(0.,1.)-SWELL(0.,-1.);
 c=lerp(c,tide.colour(swell)*clamp(1.+1.6*slope,.35,1.9),saturate(abs(swell)*2.6)*.85);
}

// Borders and coasts, from how far away the nearest one is.
float2 border=Texture2DSampleLevel(Borders,BordersSampler,uv,max(0.,log2(pixel/4892.))).rg*40000.;
border=(1.-smoothstep(max(pixel*.6,250.),max(pixel*1.7,900.),border))*Look.x;
c=lerp(c,float3(.62,.72,.80),border.g*.30);
c=lerp(c,float3(.95,.80,.45),border.r*.65);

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
// Where the blast is oval: the distance at which it would be as strong if it were round. BlastSource in Simulation.cpp.
float rim=r;
if(Oval.x>0.) {
 float2 way=p.xy/max(length(p.xy),1.);
 float along=way.x>0.?Oval.z:Oval.y;
 float share=Oval.x*along/length(float2(Oval.x*way.x,along*way.y));
 rim=sqrt(max(0.,(r*r+Oval.w*Oval.w)*pow(share,-1.28205)-Oval.w*Oval.w));
}
float inWood=(1.-smoothstep(Zones.x*.97,Zones.x*1.01,rim))*step(1.,Zones.x)*step(r,Fronts.x);
float inGlass=(1.-smoothstep(Zones.y*.97,Zones.y*1.01,rim))*step(1.,Zones.y)*step(r,Fronts.x);
c=lerp(c,c*float3(1.5,.72,.55),inWood*.55);
c=lerp(c,c*float3(1.25,1.1,.72),inGlass*(1.-inWood)*.45);

float3 lines=0.;
lines+=c*abs(swell)*.05; // so that they can be made out at night
lines+=float3(.45,.75,1.)*n.ring(r,Fronts.x,pixel*2.,pixel)*1.2;
lines+=float3(.55,.95,.5)*n.ring(r,Fronts.y,pixel*1.,pixel)*.4;
lines+=float3(1.,.42,.1)*n.ring(r,Fronts.z,pixel*1.,pixel)*.9*step(.5,frac(atan2(p.y,p.x)*19.1));
return Part<.5 ? float4(c,1.) : float4(lines+glow*Melt.rgb*2.2*(.55+.9*grain),1.);
"""


def import_texture(file, **properties):
    name = os.path.splitext(file)[0]
    task = u.AssetImportTask()
    for key, value in {
        "filename": os.path.join(os.path.dirname(os.path.abspath(__file__)), "Source", file),
        "destination_path": "/Game/Materials",
        "destination_name": "T_" + name,
        "automated": True,
        "replace_existing": True,
        "save": True,
        "factory": u.TextureFactory(),  # the newer importer keeps the full path of the file in the asset
    }.items():
        task.set_editor_property(key, value)
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = assets.load_asset("/Game/Materials/T_" + name)
    assert texture, name
    for key, value in properties.items():
        texture.set_editor_property(key, value)
    assert assets.save_loaded_asset(texture, False)
    return texture


def map_inputs(mat):
    result = {name: (vector(mat, name), "RGBA") for name in ("Fronts", "Zones", "Oval", "Look", "Melt", "Sharp", "Tide")}
    result |= {name: (vector(mat, name), "RGB") for name in ("East", "North", "Up", "SharpAt", "SharpEast", "SharpNorth")}
    for name, texture in {"Earth": earth, "Borders": borders, "Near0": earth, "Near1": earth, "Near2": earth, "Waves": borders}.items():
        result[name] = (node(mat, "TextureObjectParameter", parameter_name=name, texture=texture, sampler_type=KINDS[texture]), "")
    return result


earth = import_texture("Earth.jpg")
borders = import_texture("Borders.png", srgb=False, compression_settings=u.TextureCompressionSettings.TC_MASKS)
KINDS = {earth: u.MaterialSamplerType.SAMPLERTYPE_COLOR, borders: u.MaterialSamplerType.SAMPLERTYPE_MASKS}
ground = material("M_Ground")
where = node(ground, "WorldPosition")
params = map_inputs(ground)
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

# The simulated rock. It uses the ground's own map lookup so that the two meet without a seam, but looks the
# map up where the rock came from, so the continents are carried along and torn apart.
#   From = direction from Earth's centre to where it lay (x, y)
#   Rock = depth it came from in particle spacings, shock pressure in GPa
#   Hot  = its temperature as a share of 2550 K
#   View = cut open to show the shock wave (0 or 1), seconds since the impact
HEAT = """
struct Heat {
 // glowColour() of the physics core, with the brightness spread out for the screen.
 float3 glow(float T) {
  float level=saturate((T-800.)/2200.);
  return float3(1.,exp(.4844-3618.4/max(T,800.)),exp(2.1179-12187./max(T,800.)))*level*(.35+3.*level*level);
 }
 // cloudSkinTemperature() of the physics core.
 float cloud(float T,float seconds) {
  float seen=min(T,2300.);
  return seen*pow(1.+1.5751e-10*seen*seen*seen*seen*seconds/max(T-.7*seen,1.),-.125);
 }
 // Lava skin: heat conducted up from below equals heat radiated away, as for the melt in the physics core.
 float melt(float T,float seconds) {
  float b=28.35*sqrt(3.1416e-6*seconds), u=T/1000.;
  for(int k=0;k<5;k++) u-=(u+b*u*u*u*u-T/1000.)/(1.+4.*b*u*u*u);
  return u*1000.;
 }
 // Share of the surface that is younger than here. Noise near its middle value forms a network of cracks.
 float younger(float noise) { return tanh(7.4*abs(noise-.5)); }
};
Heat h;
"""
fluid = material("M_Fluid")
fluid_code = HEAT + code
for old, new in (
    ("float3 d=normalize(out3);", "float3 d=float3(From,sqrt(max(0.,1.-dot(From,From))));"),
    ("cloud*=step(Fronts.x,r);", "cloud*=step(Fronts.x,r)*(1.-smoothstep(.65,.9,Rock.x));"),
    (
        "float3 lines=0.;",
        """float rough=.5*n.at(p/9.e3)+.3*n.at(p/2.7e4+7.)+.2*n.at(p/8.e4+13.);
float3 stone=lerp(float3(.055,.047,.042),float3(.23,.20,.17),rough);
c=lerp(c,stone,smoothstep(.75,1.3,Rock.x));
// The splash stretches the surface at a steady rate, so its parts are of every age since the impact.
float inside=Hot.r*2550.;
float skin=lerp(h.melt(inside,View.y*h.younger(rough)),inside,View.x);
float3 lines=c*.3*View.x; // light for the cut face
// Pressure from 1 to 300 GPa on a logarithmic scale.
float shock=saturate(log2(max(Rock.y,1.))/8.2)*View.x;
lines+=lerp(float3(.05,.25,.9),float3(.75,.95,1.),shock)*shock*1.6;
lines+=h.glow(skin)*(1.-.8*shock);""",
    ),
    # Fronts run over the ground, not through the rock.
    ("lines+=float3(.45,.75,1.)*n.ring(r,Fronts.x", "lines+=float3(.45,.75,1.)*(1.-smoothstep(.75,1.3,Rock.x))*n.ring(r,Fronts.x"),
    ("n.ring(r,Fronts.y", "(1.-smoothstep(.75,1.3,Rock.x))*n.ring(r,Fronts.y"),
):
    assert fluid_code.count(old) == 1, old
    fluid_code = fluid_code.replace(old, new)


def coordinates(mat, index):
    return node(mat, "TextureCoordinate", coordinate_index=index)


params = map_inputs(fluid) | {
    "View": (vector(fluid, "View"), "RGBA"),
    "Where": (node(fluid, "WorldPosition"), ""),
    "From": (coordinates(fluid, 0), ""),
    "Rock": (coordinates(fluid, 1), ""),
    "Hot": (node(fluid, "VertexColor"), ""),
}
for part, prop in ((0, "BASE_COLOR"), (1, "EMISSIVE_COLOR")):
    shade = custom(fluid, fluid_code, {**params, "Part": (node(fluid, "Constant", r=part), "")})
    output(mask(fluid, shade, "rgb"), "", prop)
output(node(fluid, "Constant", r=0.95), "", "ROUGHNESS")
output(node(fluid, "Constant", r=0.12), "", "SPECULAR")
finish(fluid)

# Spray: each lump of the simulation is a cloud of fragments, so it is drawn as a soft, ragged puff. Only its
# place, spread, temperature and cooling skin are calculated; the raggedness, and how much light a thin cloud lets
# through, are for looks.
spray = material(
    "M_Spray",
    blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=True,
)
spray_vertex = node(spray, "VertexColor")
puff = custom(
    spray,
    NOISE
    + HEAT
    + """
float3 q=float3(At*float2(3.4,1.5),Seed.x*31.+Seed.y*17.);
float ragged=.55*n.at(q)+.3*n.at(q*2.7+5.)+.15*n.at(q*6.1+9.);
float body=saturate(1.-length(At)*(.75+.7*ragged));
float3 up=normalize(float3(Where.xy/100.,Where.z/100.+6371000.));
float day=saturate(dot(up,Sun)*3.+.25);
// A cloud flying apart grows in area with the square of time, which sets how old each part of its surface is.
float age=Seconds*(1.-sqrt(1.-h.younger(ragged)));
float3 dusty=lerp(float3(.03,.026,.023),float3(.16,.135,.115),ragged)*(.05+.95*day);
return float4(dusty+h.glow(h.cloud(Hot.r*2550.+Hot.g*25500.,age)),smoothstep(.02,.5,body)*.8*Cover);
""",
    {
        "At": (coordinates(spray, 0), ""),
        "Seed": (coordinates(spray, 1), ""),
        "Hot": (spray_vertex, ""),
        "Cover": (spray_vertex, "A"),
        "Seconds": (node(spray, "ScalarParameter", parameter_name="Seconds", default_value=0), ""),
        "Where": (node(spray, "WorldPosition"), ""),
        "Sun": (vector(spray, "SunDirection"), "RGB"),
    },
)
output(mask(spray, puff, "rgb"), "", "EMISSIVE_COLOR")
# Fades out where it meets the ground, over about the size of a puff.
fade = node(spray, "DepthFade")
assert lib.connect_material_expressions(mask(spray, puff, "a"), "", fade, "Opacity")
assert lib.connect_material_expressions(node(spray, "ScalarParameter", parameter_name="Fade", default_value=1e6), "", fade, "FadeDistance")
output(fade, "", "OPACITY")
finish(spray)

# The layer of falling debris high in the air, glowing at its calculated temperature. It is drawn half as opaque
# as calculated so that the ground beneath can still be made out.
sky = material(
    "M_Sky",
    blend_mode=u.BlendMode.BLEND_TRANSLUCENT,
    shading_model=u.MaterialShadingModel.MSM_UNLIT,
    two_sided=True,
)
sky_vertex = node(sky, "VertexColor")
veil = custom(
    sky,
    NOISE
    + HEAT
    + """
float3 d=normalize(float3(Where.xy/100.,Where.z/100.+6371000.));
float grain=.5*n.at(d*26.)+.3*n.at(d*71.+4.)+.2*n.at(d*190.+9.);
return float4(float3(.09,.075,.065)*saturate(dot(d,Sun)*3.+.2)+h.glow(Hot.r*2550.)*(.5+grain),saturate(Cover*.5*(.6+.8*grain)));
""",
    {
        "Where": (node(sky, "WorldPosition"), ""),
        "Hot": (sky_vertex, ""),
        "Cover": (sky_vertex, "A"),
        "Sun": (vector(sky, "SunDirection"), "RGB"),
    },
)
output(mask(sky, veil, "rgb"), "", "EMISSIVE_COLOR")
output(mask(sky, veil, "a"), "", "OPACITY")
finish(sky)

# The asteroid: dusty and mottled, in colours that suit what it is made of. These are for looks only.
rock = material("M_Rock")
shade = custom(
    rock,
    NOISE
    + """
float3 p=Where;
float g=.5*n.at(p*3.)+.3*n.at(p*9.)+.2*n.at(p*31.);
return float4(lerp(Dark.rgb,Light.rgb,smoothstep(.25,.75,g)),1.);
""",
    {
        "Where": (node(rock, "LocalPosition"), ""),
        "Dark": (node(rock, "VectorParameter", parameter_name="Dark", default_value=u.LinearColor(0.10, 0.092, 0.082, 1)), ""),
        "Light": (node(rock, "VectorParameter", parameter_name="Light", default_value=u.LinearColor(0.36, 0.34, 0.31, 1)), ""),
    },
)
output(mask(rock, shade, "rgb"), "", "BASE_COLOR")
output(node(rock, "ScalarParameter", parameter_name="Rough", default_value=0.95), "", "ROUGHNESS")
output(node(rock, "ScalarParameter", parameter_name="Metal", default_value=0), "", "METALLIC")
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

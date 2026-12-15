"""Generate the HANZO coupe from faceted body sections in centimetres."""
from math import cos, pi, sin, sqrt
from collections import defaultdict
from pathlib import Path

PAINT, RUBBER, GLASS, TAIL, HEAD, ALLOY, CARBON, TRIM, DECAL = range(9)
BODY, CANOPY, BONNET, BOOT, WHEEL, TRAY = range(6)
faces = []


def quad(a, b, c, d, material, part=BODY):
    faces.extend(((a, b, c, material, part), (a, c, d, material, part)))


# Rear to nose. Each station defines the rear haunch, shoulder and canopy.
sections = [
    (-112, 39, 31, 37, 25), (-106, 47, 34, 38, 30),
    (-92, 53, 39, 41, 34), (-74, 54, 40, 45, 34),
    (-53, 52, 36, 51, 33), (-35, 51, 33, 53, 32),
    (-14, 50, 32, 52, 31), (7, 50, 31, 48, 33),
    (29, 50, 32, 36, 37), (51, 51, 32, 32, 39),
    (72, 53, 33, 33, 42), (91, 51, 30, 32, 42),
    (107, 46, 25, 27, 39), (118, 36, 20, 23, 31),
]


def stations():
    """Ease longitudinal rails between styling control points."""
    for i, (a, b) in enumerate(zip(sections, sections[1:])):
        prev = sections[max(0, i-1)]
        after = sections[min(len(sections)-1, i+2)]
        yield i, a
        z = (a[0]+b[0])*.5
        yield i, (z,) + tuple((-p+9*u+9*v-q)/16 for p,u,v,q in zip(prev[1:],a[1:],b[1:],after[1:]))
    yield len(sections)-1, sections[-1]


for side in (-1, 1):
    rings = []
    for _, (z, width, belt, roof, roof_width) in stations():
        arch = max(sqrt(max(0, 1-((z-c)/19.2)**2)) for c in (-73, 78))
        profiles = ((width*.80, 8+arch*14), (width*.92, 12+arch*15),
                    (width*.97, max(belt-8,15+arch*15)), (width, belt-3),
                    (width*.96, belt), (width*.83, belt+3),
                    (roof_width, roof), (roof_width*.83, roof+2.2), (0, roof+3.1))
        rings.append([(side*x, y, z) for x, y in profiles])

    for k, (a, b) in enumerate(zip(rings, rings[1:])):
        section = k//2
        for zone in range(len(a)-1):
            glass = ((zone>=6 and (2<=section<=3 or 6<=section<=7)) or
                     (zone==5 and 3<=section<=7))
            material = GLASS if glass else TRIM if zone==0 else PAINT
            part = CANOPY if glass else BODY
            if not glass and zone>=5:
                part = BONNET if section>=8 else BOOT if section<=1 else BODY
            quad(a[zone], b[zone], b[zone+1], a[zone+1], material, part)

    # Sculpted tail fascia, with separately recessed circular lamps and black lower valance.
    rear = [(0,-112.8,31), (15,-112.8,31), (29,-112.5,30), (40,-111.8,29),
            (46,-109.5,30), (48,-105.4,31)]
    for (xa,za,ya),(xb,zb,yb) in zip(rear,rear[1:]):
        for low,high,material,offset in ((-4,8,PAINT,.4),(-13,-4,PAINT,0),
                                         (-20,-13,CARBON,2),(-23,-20,TRIM,4)):
            quad((side*xa,ya+low,za+offset),(side*xb,yb+low,zb+offset),
                 (side*xb,yb+high,zb+offset),(side*xa,ya+high,za+offset),material)
    for k in range(36):
        a,b = k*pi/18,(k+1)*pi/18

        def lamp(radius, angle, z):
            return (side*(35+radius*cos(angle)),27+radius*.9*sin(angle),z)

        quad(lamp(7.6,a,-113.2),lamp(7.6,b,-113.2),
             lamp(0,b,-113.6),lamp(0,a,-113.6),CARBON)
        if k<5 or k>=14:
            quad(lamp(7.3,a,-113.65),lamp(7.3,b,-113.65),
                 lamp(5.7,b,-113.66),lamp(5.7,a,-113.66),TAIL)
    quad((side*31.6,27,-113.75),(side*38.4,27,-113.75),
         (side*38.4,28,-113.75),(side*31.6,28,-113.75),TRIM)
    quad((side*12,12,-111),(side*31,11,-109.1),
         (side*39,15,-110),(side*21,15.5,-112),RUBBER)

    # Front splitter, angular lamp housings and tapered daytime running lamps.
    nose = rings[-1]
    for j in range(len(nose)-1):
        a, b = nose[j:j+2]
        quad((0, a[1], a[2]), a, b, (0, b[1], b[2]), CARBON if j < 2 else PAINT)
    quad((0,11,118.4),(side*22,11.2,118.4),
         (side*35,19.8,118.3),(0,22,118.4),CARBON)
    quad((side*25,19.5,118.6),(side*41,21.1,116.9),
         (side*49,26,105),(side*38,23,116.4),CARBON)
    quad((side*30,21,118.7),(side*41,22.5,117.3),
         (side*47,26,107),(side*41,23.6,117.2),HEAD)
    quad((0,8.1,117),(side*28,8.9,117),(side*38,11.1,115),(0,11,118),TRIM)

    # Mirrors and machined wheels.
    quad((side*47, 18, -49), (side*51, 20, -41),
         (side*50.1, 30, -24), (side*49, 28, -48), CARBON)
    quad((side*40, 37, 32), (side*53, 41, 31), (side*53, 42.5, 27), (side*41, 41, 27), TRIM)
    quad((side*53, 38, 29), (side*58, 40, 30), (side*57, 44, 23), (side*52, 45, 23), PAINT)
    quad((side*53, 39, 28), (side*58, 41, 28), (side*57, 43, 22.8), (side*53, 44, 22.8), GLASS)
    for z in (-73, 78):
        for k in range(28):
            a, b = k*pi/14, (k+1)*pi/14

            def rim(x, r, theta):
                offset = 2.3 if z > 0 else 0
                return (side*(x-offset), 17.8+r*sin(theta), z+r*cos(theta))

            for inner, outer, material in (
                ((43, 16.5), (50, 17.5), RUBBER), ((50, 17.5), (53, 15.9), RUBBER),
                ((53, 15.9), (53.4, 13.2), CARBON), ((53.4, 13.2), (53.1, 12.3), ALLOY),
                ((53.1, 12.3), (52.8, 3.8), ALLOY if k % 4 == 0 else CARBON),
                ((52.8, 3.8), (53.6, 0), TRIM)):
                quad(rim(*inner, a), rim(*outer, a), rim(*outer, b), rim(*inner, b), material, WHEEL)

quad((-37, 7, -80), (37, 7, -80), (37, 7, 76), (-37, 7, 76), TRIM, TRAY)


# Place mirrored coordinates on both doors so the letters read left to right.
for side in (-1,1):
    def decal(x,y):
        return (side*51.25,17.7+y,side*(x-15))

    def stroke(x0,y0,x1,y1,width=1.25):
        length = sqrt((x1-x0)**2+(y1-y0)**2)
        dx,dy = (y1-y0)*width/(2*length),(x0-x1)*width/(2*length)
        quad(decal(x0+dx,y0+dy),decal(x1+dx,y1+dy),decal(x1-dx,y1-dy),decal(x0-dx,y0-dy),DECAL)

    for segment in range(36):
        if 29<=segment<=32:
            continue
        a,b = segment*pi/18,(segment+1)*pi/18

        def ring(radius,angle):
            return decal(5.2+radius*cos(angle),5.25+radius*sin(angle))

        quad(ring(5.2,a),ring(5.2,b),ring(3.97,b),ring(3.97,a),DECAL)
    stroke(6.1,4.15,10.4,.12)
    stroke(13.1,.11,13.1,10.38)
    stroke(13.1,10.35,20.15,.15)
    stroke(20.15,.11,20.15,10.4)
    stroke(23.1,.1,30.1,10.4)
    stroke(23.1,10.4,30.1,.1)


def surface_normal(face):
    a, b, c = face[:3]
    u = tuple(b[i]-a[i] for i in range(3))
    v = tuple(c[i]-a[i] for i in range(3))
    cross = (u[1]*v[2]-u[2]*v[1],u[2]*v[0]-u[0]*v[2],u[0]*v[1]-u[1]*v[0])
    norm = sqrt(sum(x*x for x in cross))
    return tuple(x/norm for x in cross) if norm else (0,0,1)


def encoded(vertex, factor):
    return "{" + ",".join(str(round(value*factor)) for value in vertex) + "}"


def write_mesh(out, name):
    normals = [surface_normal(face) for face in faces]
    adjacent = defaultdict(list)
    for index, (*vertices, material, part) in enumerate(faces):
        for vertex in set(vertices):
            adjacent[vertex,material,part].append(normals[index])
    out.write(f"static const VehicleFace {name}[] = {{\n")
    for i, (*vertices, material, part) in enumerate(faces):
        points = ",".join(encoded(v,10) for v in vertices)
        vertex_normals = []
        for vertex in vertices:
            values = []
            for other in adjacent[vertex,material,part]:
                dot = sum(a*b for a,b in zip(normals[i],other))
                if abs(dot) > .70:
                    values.append(tuple(v if dot > 0 else -v for v in other))
            average = [sum(row) for row in zip(*values)]
            length = sqrt(sum(n*n for n in average)) or 1
            vertex_normals.append(encoded([n/length for n in average],127))
        out.write("{ {"+points+"},{"+",".join(vertex_normals)+"},"+str(material)+","+str(part)+"},\n")
    out.write("};\n")


def box(x0,x1,y0,y1,z0,z1,m):
    a,b,c,d = (x0,y0,z0),(x1,y0,z0),(x1,y1,z0),(x0,y1,z0)
    e,f,g,h = (x0,y0,z1),(x1,y0,z1),(x1,y1,z1),(x0,y1,z1)
    for side in ((a,b,c,d),(b,f,g,c),(f,e,h,g),(e,a,d,h),(d,c,g,h),(a,e,f,b)):
        quad(*side,m)


def wheel(x0,x1,base,z,radius):
    for i in range(16):
        a,b = i*pi/8,(i+1)*pi/8
        def ring(x,r,t):
            return (x,base+r*sin(t),z+r*cos(t))
        quad(ring(x0,radius,a),ring(x1,radius,a),ring(x1,radius,b),ring(x0,radius,b),RUBBER)
        for side,x in ((-1,x0),(1,x1)):
            quad(ring(x,radius,a),ring(x,radius,b),ring(x,radius*.65,b),ring(x,radius*.65,a),RUBBER)
            quad(ring(x,radius*.65,a),ring(x,radius*.65,b),
                 ring(x+side*.25,0,b),ring(x+side*.25,0,a),ALLOY if i%4==0 else CARBON)


def rear_detail(x0,x1,y0,y1,z,m):
    quad((x0,y0,z),(x1,y0,z),(x1,y1,z),(x0,y1,z),m)


def passenger(utility):
    # Lower body, greenhouse, rear glass, lower sill, bumper and wheels.
    roof = 54 if utility else 45
    end = -104 if utility else -109
    stations = [
        (end,41,28,31 if not utility else 47,32),
        (end+11,46,30,roof-3 if utility else 34,34),
        (-51,47,31,roof,33), (-12,47,31,roof+1,32),
        (30,46,30,roof-5,32), (57,46,29,32,34),
        (87,44,25,27,36), (102,38,18,22,32),
    ]
    for side in (-1,1):
        profile = [[(w*.88*side,9,z),(w*side,y-5,z),(w*.95*side,y,z),
                    (rw*side,h,z),(0,h+1,z)] for z,w,y,h,rw in stations]
        for i,(a,b) in enumerate(zip(profile,profile[1:])):
            for j in range(4):
                material = GLASS if j==2 and 1<=i<=4 or j==3 and i==4 else PAINT
                quad(a[j],b[j],b[j+1],a[j+1],material)
        for x in (side*39,):
            for z in (-70,65):
                wheel(x-4,x+4,13,z,13)
    rear_detail(-41,41,10,31,end-.2,PAINT)
    rear_detail(-30,30,33,47 if utility else 37,end-.35,GLASS)
    rear_detail(-35,35,8,12,end-.5,TRIM)
    for side in (-1,1):
        left,right = sorted((side*28,side*42))
        rear_detail(left,right,25,29,end-.7,TAIL)
        rear_detail(left,right,18,20,102.5,HEAD)


def truck():
    box(-44,44,21,106,-128,42,PAINT)
    box(-37,37,15,68,42,128,PAINT)
    box(-35,35,43,53,127,129,GLASS)
    box(-41,41,8,21,-133,-118,TRIM)
    rear_detail(-39,39,27,101,-129,ALLOY)
    for y in range(31,100,6):
        rear_detail(-38,38,y,y+1,-129.3,TRIM)
    for side in (-1,1):
        for z in (-93,-64,94):
            x = side*37
            wheel(x-6,x+6,16,z,16)
        a,b = sorted((side*30,side*41))
        rear_detail(a,b,12,17,-133.2,TAIL)
        rear_detail(a,b,97,101,-129.3,TAIL)


def bike():
    for z in (-69,69):
        wheel(-6,6,15,z,15)
    box(-5,5,18,27,-58,55,TRIM)
    box(-11,11,28,40,-39,32,PAINT)
    box(-10,10,39,44,-46,23,RUBBER)
    box(-6,6,20,32,32,60,ALLOY)
    box(-16,16,44,47,33,48,TRIM)
    rear_detail(-9,9,34,40,-48,TAIL)
    # Jacket, legs and a faceted helmet sit on the rider's actual geometry.
    box(-14,14,45,65,-22,12,TRIM)
    for side in (-1,1):
        a,b = sorted((side*9,side*16))
        box(a,b,27,48,-24,7,CARBON)
        box(a,b,49,59,8,28,TRIM)
    for ring in range(1,7):
        a,b = (ring-1)*pi/6,ring*pi/6
        for segment in range(12):
            c,d = segment*pi/6,(segment+1)*pi/6
            def helmet(u,v):
                return (10*sin(u)*cos(v),72+10*cos(u),6+10*sin(u)*sin(v))
            quad(helmet(a,c),helmet(a,d),helmet(b,d),helmet(b,c),GLASS if segment in (2,3,4) else ALLOY)


destination = Path(__file__).resolve().parents[1] / "src" / "cockpit_coupe_mesh.inc"
with destination.open("w", encoding="ascii") as output:
    write_mesh(output,"coupe_faces")
    for name, build in (("sedan_faces",lambda: passenger(False)),
                        ("van_faces",lambda: passenger(True)),("truck_faces",truck),("bike_faces",bike)):
        faces.clear()
        build()
        write_mesh(output,name)

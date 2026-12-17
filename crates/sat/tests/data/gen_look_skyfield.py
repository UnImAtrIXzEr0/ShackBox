# Reference look angles from Skyfield (MIT), used as a black box.
from skyfield.api import EarthSatellite, load, wgs84
def cs(l): return str(sum(int(c) if c.isdigit() else (1 if c=='-' else 0) for c in l[:68])%10)
ISS=("1 25544U 98067A   08264.51782528 -.00002182  00000-0 -11606-4 0  2927",
     "2 25544  51.6416 247.4627 0006703 130.5360 325.0288 15.72125391563537")
p1="1 99901U 26001A   26350.50000000  .00000100  00000-0  50000-4 0  999"
p2="2 99901  98.7000  10.0000 0012000  90.0000 270.0000 14.20000000  100"
POLAR=(p1+cs(p1), p2+cs(p2))
ts=load.timescale()
obs={"boston":(42.36,-71.06,20.0),"fiji":(-17.8,179.99,5.0),"fiji_w":(-17.8,-179.99,5.0),"north":(85.0,30.0,100.0),"south":(-89.5,0.0,2800.0)}
print("# sat, observer, lat, lon, h_m, minutes after epoch, az, el, range_km, range_rate_km_s, sublat, sublon, alt_km")
for sname,(a,b) in [("iss",ISS),("polar",POLAR)]:
    s=EarthSatellite(a,b,sname,ts)
    for oname,(la,lo,h) in obs.items():
        if sname=="iss" and oname in("north","south"): continue
        o=wgs84.latlon(la,lo,elevation_m=h)
        for k in range(0,24*60,7):
            t=s.epoch+k/1440.0
            d=(s-o).at(t)
            alt,az,dist,_,_,rr=d.frame_latlon_and_rates(o)
            g=wgs84.geographic_position_of(s.at(t))
            print(f"{sname},{oname},{la},{lo},{h},{k},{az.degrees:.6f},{alt.degrees:.6f},{dist.km:.6f},{rr.km_per_s:.9f},{g.latitude.degrees:.6f},{g.longitude.degrees:.6f},{g.elevation.km:.6f}")
print("#TLE",POLAR[0]); print("#TLE",POLAR[1])

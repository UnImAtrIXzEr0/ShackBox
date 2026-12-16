#!/usr/bin/env python3
"""The automatic UTC offset's time-zone table (src/app/tz_tab.c): which
IANA zone a GPS position is in, by a list of rectangles, the first that
holds the position winning.

    python3 tools/mktz.py            writes src/app/tz_tab.c
    python3 tools/mktz.py --check    1 failed if tz_tab.c is not what this makes

The zones are as the IANA tz database has them from 2026-12 (tzdata
2026f): British Columbia on -07, Alberta and the NWT on -06, Manitoba on
-05 and Morocco on +00 all year; earlier rules are not kept.

Coarse by design (docs/PROVENANCE.md, "Time zones"): the rectangles were
typed in by hand from geographic facts (the latitudes and longitudes of
state, province and country borders, cities and rivers), not traced from
any map or boundary dataset. Near a border the answer may be the
neighbour's; the radio always shows the zone it picked, and SET > Time Set
> UTC Offset Mode: Manual overrides it. The zones' names, standard offsets
and daylight saving rules are the IANA tz database's (public domain);
tests/tz_vectors.h checks them against it (tools/mktz_vectors.py).

A rectangle is (lat0, lat1, lon0, lon1, zone): degrees, south and west
negative, lat0 <= lat < lat1 and lon0 <= lon < lon1, kept in hundredths of
a degree. Where no rectangle holds the position (the open sea, and places
not listed), the radio uses the nautical offset, round(lon / 15) hours,
and says it is approximate.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
OUT = os.path.join(HERE, "..", "src", "app", "tz_tab.c")

# rules (src/app/tz.h TZ_*): the name in tz.c's table
RULES = ["NONE", "US", "EU", "AU", "NZ", "CHATHAM", "CHILE", "CUBA",
         "ISRAEL", "LEBANON", "EGYPT"]

# zone id: (IANA name, standard offset in quarter hours, rule)
ZONES = {
    # North America
    "HONOLULU": ("Pacific/Honolulu", -40, "NONE"),
    "ADAK": ("America/Adak", -40, "US"),
    "ANCHORAGE": ("America/Anchorage", -36, "US"),
    "JUNEAU": ("America/Juneau", -36, "US"),
    "LOS_ANGELES": ("America/Los_Angeles", -32, "US"),
    "VANCOUVER": ("America/Vancouver", -28, "NONE"),    # BC: -07 all year from 2026-11-01
    "WHITEHORSE": ("America/Whitehorse", -28, "NONE"),
    "DAWSON_CREEK": ("America/Dawson_Creek", -28, "NONE"),
    "PHOENIX": ("America/Phoenix", -28, "NONE"),
    "DENVER": ("America/Denver", -28, "US"),
    "EDMONTON": ("America/Edmonton", -24, "NONE"),      # Alberta, the NWT: -06 from 2026-11-01
    "REGINA": ("America/Regina", -24, "NONE"),
    "CHICAGO": ("America/Chicago", -24, "US"),
    "WINNIPEG": ("America/Winnipeg", -20, "NONE"),      # Manitoba, NW Ontario: -05 from 2026-11-01
    "CAMBRIDGE_BAY": ("America/Cambridge_Bay", -28, "US"),
    "RANKIN_INLET": ("America/Rankin_Inlet", -24, "US"),
    "NEW_YORK": ("America/New_York", -20, "US"),
    "TORONTO": ("America/Toronto", -20, "US"),
    "IQALUIT": ("America/Iqaluit", -20, "US"),
    "HALIFAX": ("America/Halifax", -16, "US"),
    "GOOSE_BAY": ("America/Goose_Bay", -16, "US"),
    "BLANC_SABLON": ("America/Blanc-Sablon", -16, "NONE"),
    "ST_JOHNS": ("America/St_Johns", -14, "US"),
    "MIQUELON": ("America/Miquelon", -12, "US"),
    "BERMUDA": ("Atlantic/Bermuda", -16, "US"),
    "THULE": ("America/Thule", -16, "US"),
    "NUUK": ("America/Nuuk", -8, "EU"),
    # Mexico, Central America, the Caribbean
    "TIJUANA": ("America/Tijuana", -32, "US"),
    "HERMOSILLO": ("America/Hermosillo", -28, "NONE"),
    "MAZATLAN": ("America/Mazatlan", -28, "NONE"),
    "CHIHUAHUA": ("America/Chihuahua", -24, "NONE"),
    "MEXICO_CITY": ("America/Mexico_City", -24, "NONE"),
    "CANCUN": ("America/Cancun", -20, "NONE"),
    "GUATEMALA": ("America/Guatemala", -24, "NONE"),
    "BELIZE": ("America/Belize", -24, "NONE"),
    "EL_SALVADOR": ("America/El_Salvador", -24, "NONE"),
    "TEGUCIGALPA": ("America/Tegucigalpa", -24, "NONE"),
    "MANAGUA": ("America/Managua", -24, "NONE"),
    "COSTA_RICA": ("America/Costa_Rica", -24, "NONE"),
    "PANAMA": ("America/Panama", -20, "NONE"),
    "HAVANA": ("America/Havana", -20, "CUBA"),
    "NASSAU": ("America/Nassau", -20, "US"),
    "JAMAICA": ("America/Jamaica", -20, "NONE"),
    "PORT_AU_PRINCE": ("America/Port-au-Prince", -20, "US"),
    "SANTO_DOMINGO": ("America/Santo_Domingo", -16, "NONE"),
    "PUERTO_RICO": ("America/Puerto_Rico", -16, "NONE"),
    # South America
    "BOGOTA": ("America/Bogota", -20, "NONE"),
    "GUAYAQUIL": ("America/Guayaquil", -20, "NONE"),
    "GALAPAGOS": ("Pacific/Galapagos", -24, "NONE"),
    "LIMA": ("America/Lima", -20, "NONE"),
    "RIO_BRANCO": ("America/Rio_Branco", -20, "NONE"),
    "CARACAS": ("America/Caracas", -16, "NONE"),
    "GUYANA": ("America/Guyana", -16, "NONE"),
    "PARAMARIBO": ("America/Paramaribo", -12, "NONE"),
    "CAYENNE": ("America/Cayenne", -12, "NONE"),
    "MANAUS": ("America/Manaus", -16, "NONE"),
    "BOA_VISTA": ("America/Boa_Vista", -16, "NONE"),
    "CUIABA": ("America/Cuiaba", -16, "NONE"),
    "CAMPO_GRANDE": ("America/Campo_Grande", -16, "NONE"),
    "SAO_PAULO": ("America/Sao_Paulo", -12, "NONE"),
    "NORONHA": ("America/Noronha", -8, "NONE"),
    "LA_PAZ": ("America/La_Paz", -16, "NONE"),
    "SANTIAGO": ("America/Santiago", -16, "CHILE"),
    "COYHAIQUE": ("America/Coyhaique", -12, "NONE"),
    "PUNTA_ARENAS": ("America/Punta_Arenas", -12, "NONE"),
    "EASTER": ("Pacific/Easter", -24, "CHILE"),
    "ASUNCION": ("America/Asuncion", -12, "NONE"),
    "BUENOS_AIRES": ("America/Argentina/Buenos_Aires", -12, "NONE"),
    "MONTEVIDEO": ("America/Montevideo", -12, "NONE"),
    "STANLEY": ("Atlantic/Stanley", -12, "NONE"),
    # Europe
    "REYKJAVIK": ("Atlantic/Reykjavik", 0, "NONE"),
    "FAROE": ("Atlantic/Faroe", 0, "EU"),
    "AZORES": ("Atlantic/Azores", -4, "EU"),
    "MADEIRA": ("Atlantic/Madeira", 0, "EU"),
    "CANARY": ("Atlantic/Canary", 0, "EU"),
    "LISBON": ("Europe/Lisbon", 0, "EU"),
    "LONDON": ("Europe/London", 0, "EU"),
    "DUBLIN": ("Europe/Dublin", 0, "EU"),
    "PARIS": ("Europe/Paris", 4, "EU"),
    "MADRID": ("Europe/Madrid", 4, "EU"),
    "ROME": ("Europe/Rome", 4, "EU"),
    "ZURICH": ("Europe/Zurich", 4, "EU"),
    "BRUSSELS": ("Europe/Brussels", 4, "EU"),
    "VIENNA": ("Europe/Vienna", 4, "EU"),
    "PRAGUE": ("Europe/Prague", 4, "EU"),
    "BUDAPEST": ("Europe/Budapest", 4, "EU"),
    "BELGRADE": ("Europe/Belgrade", 4, "EU"),
    "BERLIN": ("Europe/Berlin", 4, "EU"),
    "WARSAW": ("Europe/Warsaw", 4, "EU"),
    "OSLO": ("Europe/Oslo", 4, "EU"),
    "TIRANE": ("Europe/Tirane", 4, "EU"),
    "HELSINKI": ("Europe/Helsinki", 8, "EU"),
    "TALLINN": ("Europe/Tallinn", 8, "EU"),
    "RIGA": ("Europe/Riga", 8, "EU"),
    "VILNIUS": ("Europe/Vilnius", 8, "EU"),
    "KYIV": ("Europe/Kyiv", 8, "EU"),
    "CHISINAU": ("Europe/Chisinau", 8, "EU"),            # EU rules since 2022
    "BUCHAREST": ("Europe/Bucharest", 8, "EU"),
    "SOFIA": ("Europe/Sofia", 8, "EU"),
    "ATHENS": ("Europe/Athens", 8, "EU"),
    "NICOSIA": ("Asia/Nicosia", 8, "EU"),
    "KALININGRAD": ("Europe/Kaliningrad", 8, "NONE"),
    "MINSK": ("Europe/Minsk", 12, "NONE"),
    "ISTANBUL": ("Europe/Istanbul", 12, "NONE"),
    "SIMFEROPOL": ("Europe/Simferopol", 12, "NONE"),
    "MOSCOW": ("Europe/Moscow", 12, "NONE"),
    "SAMARA": ("Europe/Samara", 16, "NONE"),
    "SARATOV": ("Europe/Saratov", 16, "NONE"),
    "ASTRAKHAN": ("Europe/Astrakhan", 16, "NONE"),
    # Africa
    "CASABLANCA": ("Africa/Casablanca", 0, "NONE"),     # +00 all year from 2026-09-20
    "EL_AAIUN": ("Africa/El_Aaiun", 0, "NONE"),
    "ALGIERS": ("Africa/Algiers", 4, "NONE"),
    "TUNIS": ("Africa/Tunis", 4, "NONE"),
    "TRIPOLI": ("Africa/Tripoli", 8, "NONE"),
    "CAIRO": ("Africa/Cairo", 8, "EGYPT"),
    "KHARTOUM": ("Africa/Khartoum", 8, "NONE"),
    "JUBA": ("Africa/Juba", 8, "NONE"),
    "ABIDJAN": ("Africa/Abidjan", 0, "NONE"),
    "CAPE_VERDE": ("Atlantic/Cape_Verde", -4, "NONE"),
    "LAGOS": ("Africa/Lagos", 4, "NONE"),
    "LUANDA": ("Africa/Luanda", 4, "NONE"),
    "LUBUMBASHI": ("Africa/Lubumbashi", 8, "NONE"),
    "MAPUTO": ("Africa/Maputo", 8, "NONE"),
    "JOHANNESBURG": ("Africa/Johannesburg", 8, "NONE"),
    "WINDHOEK": ("Africa/Windhoek", 8, "NONE"),
    "KIGALI": ("Africa/Kigali", 8, "NONE"),
    "BUJUMBURA": ("Africa/Bujumbura", 8, "NONE"),
    "BLANTYRE": ("Africa/Blantyre", 8, "NONE"),
    "LUSAKA": ("Africa/Lusaka", 8, "NONE"),
    "DAR_ES_SALAAM": ("Africa/Dar_es_Salaam", 12, "NONE"),
    "KAMPALA": ("Africa/Kampala", 12, "NONE"),
    "NAIROBI": ("Africa/Nairobi", 12, "NONE"),
    "ADDIS_ABABA": ("Africa/Addis_Ababa", 12, "NONE"),
    "ASMARA": ("Africa/Asmara", 12, "NONE"),
    "ANTANANARIVO": ("Indian/Antananarivo", 12, "NONE"),
    # Asia
    "JERUSALEM": ("Asia/Jerusalem", 8, "ISRAEL"),
    "BEIRUT": ("Asia/Beirut", 8, "LEBANON"),
    "AMMAN": ("Asia/Amman", 12, "NONE"),
    "DAMASCUS": ("Asia/Damascus", 12, "NONE"),
    "BAGHDAD": ("Asia/Baghdad", 12, "NONE"),
    "RIYADH": ("Asia/Riyadh", 12, "NONE"),
    "TEHRAN": ("Asia/Tehran", 14, "NONE"),
    "DUBAI": ("Asia/Dubai", 16, "NONE"),
    "MUSCAT": ("Asia/Muscat", 16, "NONE"),
    "TBILISI": ("Asia/Tbilisi", 16, "NONE"),
    "YEREVAN": ("Asia/Yerevan", 16, "NONE"),
    "BAKU": ("Asia/Baku", 16, "NONE"),
    "KABUL": ("Asia/Kabul", 18, "NONE"),
    "KARACHI": ("Asia/Karachi", 20, "NONE"),
    "TASHKENT": ("Asia/Tashkent", 20, "NONE"),
    "ALMATY": ("Asia/Almaty", 20, "NONE"),
    "YEKATERINBURG": ("Asia/Yekaterinburg", 20, "NONE"),
    "KOLKATA": ("Asia/Kolkata", 22, "NONE"),
    "COLOMBO": ("Asia/Colombo", 22, "NONE"),
    "KATHMANDU": ("Asia/Kathmandu", 23, "NONE"),
    "THIMPHU": ("Asia/Thimphu", 24, "NONE"),
    "DHAKA": ("Asia/Dhaka", 24, "NONE"),
    "BISHKEK": ("Asia/Bishkek", 24, "NONE"),
    "URUMQI": ("Asia/Urumqi", 24, "NONE"),
    "OMSK": ("Asia/Omsk", 24, "NONE"),
    "YANGON": ("Asia/Yangon", 26, "NONE"),
    "BANGKOK": ("Asia/Bangkok", 28, "NONE"),
    "JAKARTA": ("Asia/Jakarta", 28, "NONE"),
    "HOVD": ("Asia/Hovd", 28, "NONE"),
    "NOVOSIBIRSK": ("Asia/Novosibirsk", 28, "NONE"),
    "KRASNOYARSK": ("Asia/Krasnoyarsk", 28, "NONE"),
    "SHANGHAI": ("Asia/Shanghai", 32, "NONE"),
    "TAIPEI": ("Asia/Taipei", 32, "NONE"),
    "MANILA": ("Asia/Manila", 32, "NONE"),
    "KUALA_LUMPUR": ("Asia/Kuala_Lumpur", 32, "NONE"),
    "MAKASSAR": ("Asia/Makassar", 32, "NONE"),
    "ULAANBAATAR": ("Asia/Ulaanbaatar", 32, "NONE"),
    "IRKUTSK": ("Asia/Irkutsk", 32, "NONE"),
    "SEOUL": ("Asia/Seoul", 36, "NONE"),
    "TOKYO": ("Asia/Tokyo", 36, "NONE"),
    "JAYAPURA": ("Asia/Jayapura", 36, "NONE"),
    "DILI": ("Asia/Dili", 36, "NONE"),
    "YAKUTSK": ("Asia/Yakutsk", 36, "NONE"),
    "VLADIVOSTOK": ("Asia/Vladivostok", 40, "NONE"),
    "SAKHALIN": ("Asia/Sakhalin", 44, "NONE"),
    "MAGADAN": ("Asia/Magadan", 44, "NONE"),
    "KAMCHATKA": ("Asia/Kamchatka", 48, "NONE"),
    # Australia and the Pacific
    "PERTH": ("Australia/Perth", 32, "NONE"),
    "DARWIN": ("Australia/Darwin", 38, "NONE"),
    "ADELAIDE": ("Australia/Adelaide", 38, "AU"),
    "BROKEN_HILL": ("Australia/Broken_Hill", 38, "AU"),
    "BRISBANE": ("Australia/Brisbane", 40, "NONE"),
    "SYDNEY": ("Australia/Sydney", 40, "AU"),
    "MELBOURNE": ("Australia/Melbourne", 40, "AU"),
    "HOBART": ("Australia/Hobart", 40, "AU"),
    "NORFOLK": ("Pacific/Norfolk", 44, "AU"),
    "PORT_MORESBY": ("Pacific/Port_Moresby", 40, "NONE"),
    "BOUGAINVILLE": ("Pacific/Bougainville", 44, "NONE"),
    "AUCKLAND": ("Pacific/Auckland", 48, "NZ"),
    "CHATHAM": ("Pacific/Chatham", 51, "CHATHAM"),
    "FIJI": ("Pacific/Fiji", 48, "NONE"),
    "MAJURO": ("Pacific/Majuro", 48, "NONE"),
    "NAURU": ("Pacific/Nauru", 48, "NONE"),
    "TONGATAPU": ("Pacific/Tongatapu", 52, "NONE"),
    "APIA": ("Pacific/Apia", 52, "NONE"),
    "FAKAOFO": ("Pacific/Fakaofo", 52, "NONE"),
    "KANTON": ("Pacific/Kanton", 52, "NONE"),
    "KIRITIMATI": ("Pacific/Kiritimati", 56, "NONE"),
    "RAROTONGA": ("Pacific/Rarotonga", -40, "NONE"),
    "MARQUESAS": ("Pacific/Marquesas", -38, "NONE"),
    "PITCAIRN": ("Pacific/Pitcairn", -32, "NONE"),
}

BOXES = []


def box(lat0, lat1, lon0, lon1, zone):
    BOXES.append((lat0, lat1, lon0, lon1, zone))


def band(lat0, lat1, edges, zones):
    """west to east across a latitude band: zones[i] from edges[i] to edges[i + 1]"""
    assert len(edges) == len(zones) + 1, (lat0, lat1)
    for i, z in enumerate(zones):
        box(lat0, lat1, edges[i], edges[i + 1], z)


# ---------------------------------------------------------------- North America
# the exceptions first, then the latitude bands below
box(18.5, 22.5, -160.5, -154.5, "HONOLULU")
box(50.5, 56.0, -180.0, -169.0, "ADAK")                    # the western Aleutians
box(50.5, 54.0, 172.0, 180.0, "ADAK")
box(54.6, 56.0, -133.6, -130.0, "JUNEAU")                  # the Alaska panhandle
box(56.0, 57.6, -136.6, -132.0, "JUNEAU")
box(57.6, 59.0, -137.6, -133.4, "JUNEAU")
box(59.0, 60.0, -141.0, -135.1, "JUNEAU")
box(51.0, 72.0, -169.0, -141.0, "ANCHORAGE")
box(60.0, 62.0, -141.0, -124.0, "WHITEHORSE")              # Yukon: -07 all year since 2020
box(62.0, 65.0, -141.0, -130.0, "WHITEHORSE")
box(65.0, 69.7, -141.0, -134.5, "WHITEHORSE")
box(55.0, 60.0, -124.5, -120.0, "DAWSON_CREEK")            # BC's Peace River and Fort Nelson
box(49.0, 60.0, -110.0, -101.5, "REGINA")                  # Saskatchewan: no DST
box(32.2, 32.45, -64.95, -64.6, "BERMUDA")
box(76.0, 79.0, -73.0, -60.0, "THULE")                     # Pituffik
box(59.5, 69.0, -57.5, -26.0, "NUUK")                      # Greenland (Iceland is east of -26)
box(69.0, 84.0, -60.0, -10.0, "NUUK")
box(46.7, 47.2, -56.5, -56.1, "MIQUELON")
box(46.6, 51.7, -59.5, -52.5, "ST_JOHNS")                  # Newfoundland
box(51.4, 52.5, -57.2, -55.5, "ST_JOHNS")                  # southern Labrador's coast
box(50.0, 51.5, -63.0, -57.12, "BLANC_SABLON")             # Quebec's Lower North Shore: AST, no DST
box(52.0, 54.5, -67.5, -55.5, "GOOSE_BAY")                 # Labrador
box(54.5, 60.4, -66.0, -59.5, "GOOSE_BAY")
box(48.3, 49.0, -126.0, -123.2, "VANCOUVER")               # southern Vancouver Island
box(48.65, 49.0, -95.15, -90.0, "WINNIPEG")                # NW Ontario along the Rainy River
box(65.0, 84.0, -120.7, -102.0, "CAMBRIDGE_BAY")           # western Nunavut: still MST/MDT
box(42.35, 45.0, -82.4, -79.0, "TORONTO")                  # southern Ontario (names only)
box(43.6, 45.0, -79.0, -76.4, "TORONTO")

# Mexico (no DST since 2022 but at the US border, where the US bands below
# reach: Tijuana, Ciudad Juarez, Ojinaga, Piedras Negras to Matamoros),
# Central America, the Caribbean
box(28.0, 32.5, -117.3, -114.75, "TIJUANA")                # Baja California
box(22.8, 28.0, -115.3, -109.3, "MAZATLAN")                # Baja California Sur
box(26.3, 31.3, -115.0, -108.5, "HERMOSILLO")              # Sonora
box(32.4, 32.8, -114.82, -114.6, "PHOENIX")                # Yuma
box(31.3, 37.0, -114.6, -109.05, "PHOENIX")                # Arizona (the Navajo Nation keeps DST: not here)
box(25.0, 28.6, -108.5, -100.3, "MEXICO_CITY")             # Coahuila, Durango, Monterrey
box(28.6, 29.5, -108.5, -104.9, "CHIHUAHUA")
box(29.5, 31.0, -108.5, -105.8, "CHIHUAHUA")
box(31.0, 31.6, -108.5, -106.6, "CHIHUAHUA")
box(25.0, 27.2, -100.3, -99.3, "MEXICO_CITY")
box(25.0, 25.8, -99.3, -97.0, "MEXICO_CITY")
box(24.0, 26.9, -109.5, -106.3, "MAZATLAN")                # Sinaloa
box(22.5, 24.0, -107.0, -105.4, "MAZATLAN")
box(21.0, 22.5, -105.8, -104.4, "MAZATLAN")                # Nayarit
box(7.1, 9.7, -82.9, -77.1, "PANAMA")
box(8.0, 11.3, -86.0, -82.55, "COSTA_RICA")
box(10.7, 15.0, -87.7, -83.0, "MANAGUA")
box(12.9, 16.5, -89.4, -83.1, "TEGUCIGALPA")
box(13.1, 14.5, -90.2, -87.6, "EL_SALVADOR")
box(15.9, 18.5, -89.2, -87.5, "BELIZE")
box(13.7, 17.8, -92.3, -88.2, "GUATEMALA")
box(18.3, 19.5, -89.2, -86.7, "CANCUN")                    # Quintana Roo
box(19.5, 21.7, -88.0, -86.7, "CANCUN")
box(14.5, 25.0, -118.0, -86.7, "MEXICO_CITY")
box(19.8, 23.3, -85.0, -74.1, "HAVANA")
box(20.9, 27.3, -79.4, -72.7, "NASSAU")
box(17.7, 18.6, -78.4, -76.1, "JAMAICA")
box(17.5, 20.1, -74.5, -71.7, "PORT_AU_PRINCE")
box(17.4, 20.0, -71.7, -68.3, "SANTO_DOMINGO")
box(17.8, 18.6, -68.0, -65.2, "PUERTO_RICO")
box(10.0, 18.6, -65.2, -59.0, "PUERTO_RICO")               # the Lesser Antilles: AST, no DST

# the United States and Canada, south to north: Pacific | Mountain | Central
# | Eastern (| Atlantic). The edges follow the state lines and the counties
# that keep another zone (west Texas, the Nebraska and Kansas panhandles,
# the Dakotas west of the Missouri, Idaho's north, NW and SW Indiana,
# western Kentucky and middle Tennessee, the Florida panhandle, Michigan's
# western Upper Peninsula, NW Ontario, the BC Rockies).
LA, DEN, CHI, NY, TOR, HAL = "LOS_ANGELES", "DENVER", "CHICAGO", "NEW_YORK", "TORONTO", "HALIFAX"
VAN, EDM, WPG = "VANCOUVER", "EDMONTON", "WINNIPEG"
band(24.0, 25.0, [-84.0, -79.0], [NY])
band(25.0, 29.0, [-104.9, -85.0, -79.0], [CHI, NY])
band(29.0, 31.0, [-106.7, -104.9, -85.0, -79.0], [DEN, CHI, NY])
band(31.0, 32.0, [-109.05, -104.9, -85.0, -78.5], [DEN, CHI, NY])
band(32.0, 32.85, [-126.0, -114.6, -103.05, -85.0, -78.0], [LA, DEN, CHI, NY])
band(32.85, 35.0, [-126.0, -114.6, -103.05, -85.6, -74.0], [LA, DEN, CHI, NY])
band(35.0, 35.4, [-126.0, -114.6, -103.05, -85.5, -74.0], [LA, DEN, CHI, NY])
band(35.4, 36.0, [-126.0, -114.6, -103.05, -84.75, -74.0], [LA, DEN, CHI, NY])
band(36.0, 36.5, [-126.0, -114.05, -103.05, -84.75, -74.0], [LA, DEN, CHI, NY])
band(36.5, 36.6, [-126.0, -114.05, -103.0, -84.75, -74.0], [LA, DEN, CHI, NY])
band(36.6, 37.0, [-126.0, -114.05, -103.0, -85.5, -74.0], [LA, DEN, CHI, NY])
band(37.0, 37.5, [-126.0, -114.05, -101.5, -85.5, -72.0], [LA, DEN, CHI, NY])
band(37.5, 38.55, [-126.0, -114.05, -101.5, -86.3, -72.0], [LA, DEN, CHI, NY])
band(38.55, 40.0, [-126.0, -114.05, -101.5, -87.53, -70.0], [LA, DEN, CHI, NY])
band(40.0, 40.7, [-126.0, -114.05, -101.4, -87.53, -69.0], [LA, DEN, CHI, NY])
band(40.7, 41.76, [-126.0, -114.05, -101.4, -86.5, -69.0], [LA, DEN, CHI, NY])
band(41.76, 42.0, [-126.0, -114.05, -101.4, -87.6, -69.0], [LA, DEN, CHI, NY])
box(44.4, 45.4, -88.0, -86.8, CHI)                         # Wisconsin's Door peninsula
band(42.0, 43.0, [-126.0, -117.2, -101.4, -87.6, -66.95], [LA, DEN, CHI, NY])
band(43.0, 45.0, [-126.0, -117.2, -100.5, -87.6, -66.95, -59.5], [LA, DEN, CHI, NY, HAL])
band(45.0, 45.5, [-126.0, -117.2, -100.5, -87.6, -84.0, -71.0, -66.95, -59.5], [LA, DEN, CHI, NY, TOR, NY, HAL])
band(45.5, 45.9, [-126.0, -115.3, -100.5, -87.6, -84.0, -71.0, -67.4, -59.5], [LA, DEN, CHI, NY, TOR, NY, HAL])
band(45.9, 47.3, [-126.0, -115.3, -101.5, -87.6, -84.0, -71.0, -67.8, -59.5], [LA, DEN, CHI, NY, TOR, NY, HAL])
band(47.3, 47.5, [-126.0, -115.3, -104.05, -87.6, -84.0, -71.0, -67.8, -59.5], [LA, DEN, CHI, NY, TOR, NY, HAL])
band(47.5, 48.0, [-126.0, -116.05, -104.05, -87.6, -84.0, -68.3, -59.5], [LA, DEN, CHI, NY, TOR, HAL])
band(48.0, 49.0, [-126.0, -116.05, -104.05, -90.0, -63.0, -52.0], [LA, DEN, CHI, TOR, HAL])
band(49.0, 51.0, [-134.0, -117.3, -101.5, -90.0, -63.0, -52.0], [VAN, EDM, WPG, TOR, HAL])
band(51.0, 51.8, [-134.0, -117.3, -101.5, -90.0, -55.5], [VAN, EDM, WPG, TOR])
band(51.8, 53.8, [-134.0, -118.5, -101.5, -90.0, -55.5], [VAN, EDM, WPG, TOR])
band(53.8, 57.0, [-134.0, -120.0, -101.5, -90.0, -55.5], [VAN, EDM, WPG, TOR])
band(57.0, 60.0, [-141.0, -120.0, -101.5, -85.0, -55.5], [VAN, EDM, WPG, TOR])
band(60.0, 84.0, [-141.0, -102.0, -85.0, -55.0], [EDM, "RANKIN_INLET", "IQALUIT"])

# ---------------------------------------------------------------- South America
box(-1.5, 0.7, -92.0, -89.2, "GALAPAGOS")
box(-5.0, 1.5, -81.1, -75.2, "GUAYAQUIL")
box(-4.3, 6.3, -79.1, -67.3, "BOGOTA")
box(6.3, 7.1, -79.1, -71.0, "BOGOTA")
box(7.1, 11.0, -79.1, -72.3, "BOGOTA")
box(11.0, 12.5, -75.5, -72.2, "BOGOTA")
box(-11.15, -7.1, -74.0, -66.6, "RIO_BRANCO")              # Acre
box(-18.4, 0.0, -81.4, -68.65, "LIMA")
box(-27.3, -26.9, -109.5, -109.2, "EASTER")
box(-49.2, -43.6, -76.0, -71.0, "COYHAIQUE")               # Aysen: -03 all year since 2025
box(-56.0, -48.6, -76.0, -66.4, "PUNTA_ARENAS")            # Magallanes: -03 all year
box(-27.0, -17.5, -71.0, -68.2, "SANTIAGO")
box(-37.0, -27.0, -73.0, -69.8, "SANTIAGO")
box(-48.6, -37.0, -76.0, -71.4, "SANTIAGO")
box(-27.6, -19.3, -62.65, -54.25, "ASUNCION")              # -03 all year since 2024
box(-22.9, -9.65, -69.65, -57.45, "LA_PAZ")
box(-35.0, -33.8, -58.0, -53.0, "MONTEVIDEO")
box(-33.8, -30.0, -58.45, -53.0, "MONTEVIDEO")
box(-52.5, -51.0, -61.5, -57.6, "STANLEY")
box(-56.0, -21.75, -73.6, -53.6, "BUENOS_AIRES")
box(1.1, 8.6, -61.4, -56.5, "GUYANA")
box(0.6, 12.3, -73.4, -59.8, "CARACAS")
box(1.8, 6.1, -58.1, -53.95, "PARAMARIBO")
box(2.1, 5.8, -54.6, -51.6, "CAYENNE")
box(-1.6, 5.3, -64.9, -58.9, "BOA_VISTA")
box(-9.9, 2.3, -73.9, -56.1, "MANAUS")
box(-18.0, -7.3, -66.8, -50.2, "CUIABA")
box(-24.1, -17.0, -58.2, -51.0, "CAMPO_GRANDE")
box(-4.0, -3.7, -32.6, -32.3, "NORONHA")
box(-34.0, 5.3, -60.0, -28.8, "SAO_PAULO")

# ---------------------------------------------------------------- Europe
box(63.0, 67.0, -25.0, -13.0, "REYKJAVIK")
box(61.3, 62.5, -7.8, -6.2, "FAROE")
box(36.8, 40.0, -31.5, -24.5, "AZORES")
box(32.3, 33.3, -17.5, -16.0, "MADEIRA")
box(27.5, 29.5, -18.3, -13.3, "CANARY")
box(36.9, 38.2, -9.6, -7.45, "LISBON")
box(38.2, 39.7, -9.6, -7.0, "LISBON")
box(39.7, 41.0, -9.6, -6.9, "LISBON")
box(41.0, 41.9, -9.0, -6.2, "LISBON")
box(41.9, 42.15, -8.9, -8.1, "LISBON")
box(54.0, 55.35, -8.0, -5.4, "LONDON")                     # Northern Ireland
box(51.3, 55.5, -10.7, -5.9, "DUBLIN")
box(49.1, 49.8, -2.8, -2.0, "LONDON")                      # the Channel Islands
box(49.8, 50.1, -6.5, -4.5, "LONDON")                      # Scilly, the Lizard
box(50.1, 51.15, -6.5, 1.45, "LONDON")
box(51.15, 61.0, -8.2, 1.9, "LONDON")
box(54.3, 55.3, 19.6, 22.9, "KALININGRAD")
box(59.8, 60.6, 19.3, 21.2, "HELSINKI")                    # Aland
box(59.7, 60.8, 21.0, 27.8, "HELSINKI")
box(60.8, 61.6, 21.0, 29.0, "HELSINKI")
box(61.6, 63.0, 21.0, 30.5, "HELSINKI")
box(63.0, 65.8, 21.5, 30.2, "HELSINKI")
box(65.8, 66.2, 24.1, 29.9, "HELSINKI")
box(66.2, 68.5, 23.7, 29.9, "HELSINKI")
box(68.5, 69.3, 20.6, 28.9, "HELSINKI")
box(69.3, 70.1, 25.8, 29.0, "HELSINKI")
box(57.5, 59.8, 21.7, 28.2, "TALLINN")
box(55.7, 57.5, 20.9, 28.2, "RIGA")
box(53.9, 55.7, 20.9, 26.0, "VILNIUS")
box(51.0, 54.9, 14.1, 23.6, "WARSAW")
box(50.3, 51.0, 16.9, 23.6, "WARSAW")
box(49.0, 50.3, 18.9, 23.6, "WARSAW")
box(51.9, 56.2, 23.2, 32.8, "MINSK")
box(45.45, 48.5, 26.6, 30.15, "CHISINAU")
box(45.2, 46.3, 20.7, 29.8, "BUCHAREST")
box(46.3, 47.0, 21.4, 29.8, "BUCHAREST")
box(47.0, 47.8, 21.85, 29.8, "BUCHAREST")
box(47.8, 48.0, 22.8, 29.8, "BUCHAREST")
box(44.3, 46.0, 32.4, 36.7, "SIMFEROPOL")                  # Crimea, as the IANA database has it
box(50.4, 52.4, 22.1, 35.0, "KYIV")
box(47.9, 50.4, 22.1, 40.0, "KYIV")
box(44.3, 47.9, 28.2, 38.3, "KYIV")
box(34.5, 35.75, 32.2, 34.65, "NICOSIA")
box(35.85, 36.5, 27.65, 28.3, "ATHENS")                    # Rhodes
box(36.6, 36.95, 26.9, 27.4, "ATHENS")                     # Kos
box(36.9, 37.4, 26.75, 27.1, "ATHENS")                     # Leros, Kalymnos
box(37.6, 37.82, 26.5, 27.1, "ATHENS")                     # Samos
box(41.1, 43.6, 41.5, 46.8, "TBILISI")
box(42.4, 43.6, 40.0, 41.5, "TBILISI")
box(40.4, 41.3, 43.45, 46.7, "YEREVAN")
box(38.8, 40.4, 44.4, 46.7, "YEREVAN")
box(38.4, 41.9, 44.8, 50.6, "BAKU")
box(35.8, 41.95, 26.65, 44.8, "ISTANBUL")
box(39.65, 42.7, 19.0, 21.05, "TIRANE")
box(34.8, 40.0, 19.3, 26.65, "ATHENS")
box(40.0, 41.0, 20.9, 26.65, "ATHENS")
box(41.0, 41.45, 22.7, 26.65, "ATHENS")
box(41.2, 43.3, 22.65, 28.7, "SOFIA")
box(43.3, 44.25, 22.4, 28.7, "SOFIA")
box(43.6, 45.2, 22.4, 29.8, "BUCHAREST")
box(74.0, 81.0, 10.0, 34.0, "OSLO")                        # Svalbard
box(69.3, 71.3, 24.2, 31.2, "OSLO")                        # Finnmark
box(35.0, 37.6, 7.5, 11.7, "TUNIS")                        # before the CET box: north Tunisia
box(36.0, 37.2, 0.9, 8.65, "ALGIERS")                      # ... and Algeria's coast
box(35.4, 36.0, -1.5, 9.0, "ALGIERS")
box(27.6, 35.85, -13.3, -1.0, "CASABLANCA")
# Central European Time: one rule and offset, so these boxes only give the
# name shown (rough country outlines; a wrong one near a border shows a
# neighbour's name, never another time)
box(36.0, 42.5, -9.3, 3.4, "MADRID")
box(42.5, 43.8, -9.3, -1.8, "MADRID")
box(41.3, 43.1, 8.5, 9.6, "PARIS")                         # Corsica
box(42.3, 43.5, -5.2, 7.0, "PARIS")
box(43.5, 46.5, -5.2, 7.55, "PARIS")
box(46.5, 48.0, -5.2, 7.0, "PARIS")
box(48.0, 49.5, -5.2, 8.2, "PARIS")
box(49.5, 51.1, -5.2, 4.1, "PARIS")
box(36.6, 42.0, 6.6, 18.6, "ROME")
box(42.0, 44.0, 6.6, 15.0, "ROME")
box(44.0, 46.0, 6.6, 13.8, "ROME")
box(46.0, 47.1, 10.4, 12.5, "ROME")
box(45.8, 47.8, 5.95, 10.5, "ZURICH")
box(49.4, 51.5, 2.5, 6.0, "BRUSSELS")                      # Belgium, Luxembourg
box(51.5, 53.6, 3.3, 7.1, "BRUSSELS")                      # the Netherlands
box(46.4, 47.6, 9.5, 13.0, "VIENNA")
box(46.4, 48.3, 13.0, 17.2, "VIENNA")
box(45.7, 48.6, 16.1, 22.9, "BUDAPEST")
box(48.5, 51.1, 12.1, 22.6, "PRAGUE")                      # Czechia, Slovakia
box(39.6, 46.6, 13.4, 23.1, "BELGRADE")                    # the former Yugoslavia
box(35.4, 71.3, -9.5, 24.2, "BERLIN")                      # the rest: Germany, Scandinavia...

# ---------------------------------------------------------------- Africa
box(20.7, 27.7, -17.2, -8.7, "EL_AAIUN")
box(30.2, 35.0, 7.5, 11.7, "TUNIS")
box(18.9, 35.4, -8.7, 12.0, "ALGIERS")
box(19.5, 33.2, 9.3, 25.0, "TRIPOLI")
box(14.7, 17.3, -25.5, -22.5, "CAPE_VERDE")
box(21.9, 31.7, 24.7, 34.25, "CAIRO")
box(27.7, 31.3, 34.25, 34.9, "CAIRO")                      # eastern Sinai
box(29.4, 33.4, 34.2, 35.6, "JERUSALEM")                   # with Gaza and the West Bank, coarsely
box(33.28, 34.7, 35.1, 36.65, "BEIRUT")
box(29.1, 33.4, 35.6, 39.3, "AMMAN")
box(32.3, 37.4, 35.6, 42.4, "DAMASCUS")
box(3.4, 15.0, 36.0, 51.5, "ADDIS_ABABA")                  # Ethiopia, Somalia, Djibouti
box(5.0, 10.5, 34.0, 36.0, "ADDIS_ABABA")
box(12.3, 18.1, 36.4, 43.2, "ASMARA")
box(3.4, 9.5, 24.0, 35.9, "JUBA")
box(8.7, 22.2, 21.8, 38.6, "KHARTOUM")
box(-2.85, -1.05, 28.85, 30.9, "KIGALI")
box(-4.5, -2.3, 29.0, 30.85, "BUJUMBURA")
box(-17.2, -9.4, 32.65, 35.95, "BLANTYRE")
box(-11.75, -8.2, 29.0, 33.7, "LUSAKA")
box(-11.75, -10.5, 34.9, 40.6, "MAPUTO")
box(-11.75, -4.7, 29.3, 40.5, "DAR_ES_SALAAM")
box(-4.7, -2.5, 29.3, 37.5, "DAR_ES_SALAAM")
box(-2.5, -1.0, 29.3, 34.0, "DAR_ES_SALAAM")
box(-1.5, 1.0, 29.6, 35.05, "KAMPALA")
box(1.0, 4.25, 30.6, 35.05, "KAMPALA")
box(-4.75, 5.1, 33.9, 41.95, "NAIROBI")
box(4.0, 11.0, -18.0, 1.65, "ABIDJAN")                     # West Africa: GMT
box(11.0, 15.0, -18.0, 0.9, "ABIDJAN")
box(15.0, 27.3, -18.0, 4.25, "ABIDJAN")
box(-17.4, -4.3, 11.6, 24.1, "LUANDA")
box(-6.1, 23.5, 1.65, 24.0, "LAGOS")                       # West Central Africa: +01
box(-13.5, 5.4, 24.0, 31.3, "LUBUMBASHI")                  # eastern DR Congo
box(-35.0, -22.1, 16.4, 33.0, "JOHANNESBURG")
box(-29.0, -16.9, 11.7, 25.3, "WINDHOEK")
box(-35.0, -8.0, 11.5, 41.0, "MAPUTO")                     # Central Africa Time
box(-26.0, -11.3, 43.0, 50.6, "ANTANANARIVO")

# ---------------------------------------------------------------- Asia
box(22.6, 26.1, 51.5, 56.4, "DUBAI")
box(16.6, 24.5, 55.5, 59.9, "MUSCAT")
box(25.6, 26.4, 56.0, 56.5, "MUSCAT")                      # Musandam
box(25.0, 32.0, 48.6, 61.7, "TEHRAN")
box(32.0, 35.0, 45.8, 60.9, "TEHRAN")
box(35.0, 36.5, 46.0, 61.2, "TEHRAN")
box(36.5, 37.5, 45.0, 61.2, "TEHRAN")
box(37.5, 39.8, 44.0, 48.9, "TEHRAN")
box(29.0, 37.4, 38.8, 48.6, "BAGHDAD")
box(27.5, 32.2, 34.95, 55.7, "RIYADH")                     # Arabia, Yemen and the Gulf: +03
box(24.0, 27.5, 35.5, 55.7, "RIYADH")
box(19.0, 24.0, 38.7, 55.7, "RIYADH")
box(12.0, 19.0, 41.5, 55.7, "RIYADH")
box(23.6, 29.85, 61.0, 71.0, "KARACHI")
box(29.85, 31.3, 66.3, 71.0, "KARACHI")
box(31.3, 32.6, 69.0, 71.0, "KARACHI")
box(29.4, 37.1, 71.0, 74.6, "KARACHI")
box(29.4, 35.3, 60.5, 71.0, "KABUL")
box(35.3, 37.1, 62.0, 71.2, "KABUL")
box(36.5, 37.1, 71.2, 74.9, "KABUL")                       # Wakhan
box(35.5, 42.6, 75.0, 91.0, "URUMQI")                      # Xinjiang (+06, as the IANA database has it)
box(42.6, 45.5, 80.5, 96.4, "URUMQI")
box(45.5, 49.2, 83.0, 91.0, "URUMQI")
box(39.2, 43.0, 70.5, 80.3, "BISHKEK")
box(40.5, 50.6, 47.0, 87.4, "ALMATY")                      # Kazakhstan: +05 all over since 2024
box(50.6, 52.3, 50.5, 59.0, "ALMATY")
box(50.6, 55.0, 61.0, 78.0, "ALMATY")
box(35.1, 45.6, 52.4, 75.2, "TASHKENT")                    # Turkmenistan, Uzbekistan, Tajikistan
box(51.8, 54.7, 47.3, 52.6, "SAMARA")
box(49.8, 51.8, 43.0, 50.8, "SARATOV")
box(45.5, 48.9, 44.9, 49.2, "ASTRAKHAN")
box(56.0, 58.6, 51.1, 54.5, "SAMARA")                      # Udmurtia
box(54.7, 61.0, 27.0, 54.0, "MOSCOW")                      # after Finland, the Baltics, Belarus
box(41.0, 54.7, 27.0, 52.0, "MOSCOW")
box(61.0, 82.0, 27.0, 60.5, "MOSCOW")
box(45.0, 82.0, 52.0, 73.0, "YEKATERINBURG")
box(53.4, 58.7, 73.0, 76.3, "OMSK")
box(26.35, 30.45, 80.05, 88.2, "KATHMANDU")
box(26.7, 28.35, 88.75, 92.15, "THIMPHU")
box(20.6, 24.2, 88.9, 92.7, "DHAKA")
box(24.2, 25.3, 88.1, 92.5, "DHAKA")
box(25.3, 26.65, 88.4, 89.9, "DHAKA")
box(9.6, 16.0, 92.2, 98.6, "YANGON")
box(16.0, 19.5, 92.2, 97.8, "YANGON")
box(19.5, 20.5, 92.2, 98.5, "YANGON")
box(20.5, 21.9, 92.2, 101.2, "YANGON")
box(21.9, 23.5, 94.6, 99.0, "YANGON")
box(23.5, 28.6, 94.6, 98.0, "YANGON")
box(41.6, 50.3, 87.7, 96.0, "HOVD")
box(41.6, 50.3, 96.0, 119.95, "ULAANBAATAR")
box(33.0, 34.2, 124.0, 127.9, "SEOUL")
box(34.2, 40.0, 124.0, 129.6, "SEOUL")
box(37.4, 37.6, 130.7, 131.0, "SEOUL")                     # Ulleungdo
box(40.0, 41.0, 125.0, 130.95, "SEOUL")                    # North Korea, also +09
box(41.0, 42.0, 126.5, 130.95, "SEOUL")
box(42.0, 42.95, 128.5, 130.8, "SEOUL")
box(42.0, 47.5, 115.5, 131.0, "SHANGHAI")                  # China's northeast, before Russia's Far East
box(47.5, 48.5, 115.5, 134.5, "SHANGHAI")
box(48.5, 50.0, 115.5, 128.5, "SHANGHAI")
box(50.0, 53.6, 119.5, 126.0, "SHANGHAI")
box(24.0, 38.0, 122.9, 145.0, "TOKYO")
box(38.0, 41.6, 138.0, 145.0, "TOKYO")
box(41.6, 45.85, 139.3, 146.0, "TOKYO")
box(49.0, 82.0, 73.0, 98.0, "NOVOSIBIRSK")
box(50.3, 65.0, 98.0, 112.0, "IRKUTSK")
box(65.0, 82.0, 98.0, 108.0, "KRASNOYARSK")
box(50.0, 82.0, 108.0, 130.0, "YAKUTSK")
box(45.8, 54.5, 141.5, 145.0, "SAKHALIN")
box(42.2, 62.0, 130.0, 141.5, "VLADIVOSTOK")
box(62.0, 82.0, 130.0, 141.5, "YAKUTSK")
box(50.5, 60.0, 155.5, 165.0, "KAMCHATKA")
box(55.0, 73.0, 141.5, 163.0, "MAGADAN")
box(43.3, 50.9, 145.0, 157.0, "SAKHALIN")                  # the Kurils
box(60.0, 73.0, 163.0, 180.0, "KAMCHATKA")                 # Chukotka (Anadyr: also +12)
box(64.0, 72.0, -180.0, -169.0, "KAMCHATKA")
box(30.45, 36.0, 79.6, 97.0, "SHANGHAI")                   # Tibet, before India
box(28.3, 30.45, 81.0, 96.0, "SHANGHAI")
box(5.9, 9.9, 79.5, 82.0, "COLOMBO")
box(6.7, 35.7, 68.1, 97.5, "KOLKATA")
box(18.1, 20.2, 108.5, 111.2, "SHANGHAI")                  # Hainan
box(1.2, 6.5, 100.1, 104.6, "KUALA_LUMPUR")
box(5.6, 21.0, 97.3, 109.6, "BANGKOK")                     # Thailand, Laos, Cambodia, Vietnam
box(21.0, 22.4, 102.0, 107.9, "BANGKOK")
box(21.8, 25.4, 119.3, 122.1, "TAIPEI")
box(4.5, 21.2, 116.9, 126.7, "MANILA")
box(0.8, 7.4, 109.5, 119.3, "KUALA_LUMPUR")                # Sarawak, Sabah, Brunei
box(-9.5, -8.1, 124.0, 127.4, "DILI")
box(-11.0, 6.0, 95.0, 114.6, "JAKARTA")
box(-11.0, 2.0, 114.6, 125.2, "MAKASSAR")
box(-11.0, 1.0, 125.2, 140.85, "JAYAPURA")
box(18.0, 53.6, 73.5, 135.1, "SHANGHAI")                   # the rest of China

# ---------------------------------------------------------------- Australia, the Pacific
box(-35.2, -13.5, 112.9, 129.0, "PERTH")
box(-26.0, -10.9, 129.0, 138.0, "DARWIN")
box(-38.1, -26.0, 129.0, 141.0, "ADELAIDE")
box(-32.3, -31.6, 141.0, 141.9, "BROKEN_HILL")
box(-29.0, -10.0, 138.0, 148.9, "BRISBANE")
box(-28.17, -10.0, 148.9, 154.0, "BRISBANE")
box(-43.7, -39.5, 143.8, 148.5, "HOBART")
box(-39.2, -35.9, 141.0, 148.3, "MELBOURNE")               # Victoria (and southern NSW: the same)
box(-39.2, -28.0, 141.0, 154.0, "SYDNEY")
box(-29.2, -28.9, 167.8, 168.1, "NORFOLK")
box(-6.9, -4.9, 154.0, 156.0, "BOUGAINVILLE")
box(-11.7, -0.8, 140.85, 156.0, "PORT_MORESBY")
box(-44.5, -43.4, -177.0, -175.8, "CHATHAM")
box(-47.4, -34.3, 166.3, 178.7, "AUCKLAND")
box(-21.0, -12.4, 176.8, 180.0, "FIJI")
box(-21.0, -12.4, -180.0, -178.2, "FIJI")
box(4.5, 15.0, 160.5, 172.5, "MAJURO")
box(-0.7, -0.4, 166.8, 167.1, "NAURU")
box(-22.5, -15.5, -176.3, -173.6, "TONGATAPU")
box(-14.1, -13.4, -172.85, -171.35, "APIA")
box(-9.5, -8.5, -172.6, -171.1, "FAKAOFO")
box(-5.0, -2.5, -175.0, -170.5, "KANTON")
box(-11.5, 5.0, -162.0, -150.0, "KIRITIMATI")
box(-22.0, -8.0, -166.0, -157.0, "RAROTONGA")
box(-10.6, -7.8, -140.9, -138.4, "MARQUESAS")
box(-25.2, -23.8, -131.0, -124.7, "PITCAIRN")


def hundredths(v):
    return int(round(v * 100))


def make():
    ids = list(ZONES)
    index = {z: i for i, z in enumerate(ids)}
    used = set()
    for lat0, lat1, lon0, lon1, z in BOXES:
        assert z in index, z
        assert -90 <= lat0 < lat1 <= 90 and -180 <= lon0 < lon1 <= 180, (lat0, lat1, lon0, lon1, z)
        used.add(z)
    unused = [z for z in ids if z not in used]
    assert not unused, unused
    assert len(ids) < 256
    out = ["/* Made by tools/mktz.py: do not edit (the data, its sources and its",
           " * limits: there, and docs/PROVENANCE.md, \"Time zones\"). */",
           '#include "tz.h"', "",
           "const struct tz_zone tz_zones[] = {"]
    for z in ids:
        name, q, rule = ZONES[z]
        out.append(f'    {{ "{name}", {q}, TZ_{rule} }},')
    out += ["};", f"const int tz_zones_n = {len(ids)};", "",
            "/* lat0, lat1, lon0, lon1 (hundredths of a degree), zone: the first that holds the position */",
            "const struct tz_box tz_boxes[] = {"]
    for lat0, lat1, lon0, lon1, z in BOXES:
        out.append(f"    {{ {hundredths(lat0)}, {hundredths(lat1)}, {hundredths(lon0)}, "
                   f"{hundredths(lon1)}, {index[z]} }},   /* {ZONES[z][0]} */")
    out += ["};", f"const int tz_boxes_n = {len(BOXES)};", ""]
    return "\n".join(out)


def main():
    text = make()
    if sys.argv[1:] == ["--check"]:
        try:
            with open(OUT) as f:
                same = f.read() == text
        except OSError:
            same = False
        if not same:
            print("mktz: src/app/tz_tab.c is not what tools/mktz.py makes: run it")
        print(f"mktz: 1 checks, {0 if same else 1} failed")
        return 0 if same else 1
    with open(OUT, "w") as f:
        f.write(text)
    print(f"mktz: {len(ZONES)} zones, {len(BOXES)} rectangles -> {OUT}")
    return 0


if __name__ == "__main__":
    sys.exit(main())

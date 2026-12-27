# Credits for maps and pictures

`Art/map.py` downloads the world map, borders and towns, `Art/people.py` the population and `Art/relief.py` the height of the ground and sea floor. The app itself fetches the satellite pictures while it runs.

- **World map** (`Earth.jpg`): NASA Blue Marble Next Generation with shaded relief and bathymetry, from [NASA Global Imagery Browse Services](https://www.earthdata.nasa.gov/engage/open-data-services-software/earthdata-developer-portal/gibs-api). Free to use with credit.
- **Borders and coasts** (`Borders.png`): made with [Natural Earth](https://www.naturalearthdata.com). Public domain.
- **Towns** (`Content/Data/Places.tsv.gz`): [GeoNames](https://www.geonames.org), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Shortened to names, positions, populations and regions, and a few letters that Unreal's font lacks were simplified.
- **Satellite pictures**: [EOxCloudless](https://cloudless.eox.at) by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2016), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Their brightness is matched to the world map.
- **Population** (`Content/Data/People.bin`): GHS-POP R2023A, epoch 2025, by the European Commission, Joint Research Centre (JRC). Schiavina M., Freire S., Carioli A., MacManus K. (2023): *GHS-POP R2023A - GHS population grid multitemporal (1975-2030)*, [doi:10.2905/2FF68A52-5B5B-4A22-8F40-C41DA8332CFE](https://doi.org/10.2905/2FF68A52-5B5B-4A22-8F40-C41DA8332CFE). © European Union, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Changed: counts rounded and compressed, see [Docs/PEOPLE.md](../../Docs/PEOPLE.md).
- **Height of the ground and sea floor** (`Content/Data/Relief.bin`, made by `Art/relief.py`): [ETOPO 2022](https://doi.org/10.25921/fd45-gt74), NOAA National Centers for Environmental Information, [CC0](https://creativecommons.org/publicdomain/zero/1.0/). Coasts from [Natural Earth](https://www.naturalearthdata.com). Public domain.

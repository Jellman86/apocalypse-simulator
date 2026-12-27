# Credits for maps and pictures

`Art/map.py` downloads everything here except the satellite pictures, which the app fetches while it runs, and the population, which comes from `Art/people.py`.

- **World map** (`Earth.jpg`): NASA Blue Marble Next Generation with shaded relief and bathymetry, from [NASA Global Imagery Browse Services](https://www.earthdata.nasa.gov/engage/open-data-services-software/earthdata-developer-portal/gibs-api). Free to use with credit.
- **Borders and coasts** (`Borders.png`): made with [Natural Earth](https://www.naturalearthdata.com). Public domain.
- **Towns** (`Content/Data/Places.tsv.gz`): [GeoNames](https://www.geonames.org), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Shortened to names, positions, populations and regions, and a few letters that Unreal's font lacks were simplified.
- **Satellite pictures**: [EOxCloudless](https://cloudless.eox.at) by EOX IT Services GmbH (Contains modified Copernicus Sentinel data 2016), [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Their brightness is matched to the world map.
- **Population** (`Content/Data/People.bin`): GHS-POP R2023A, epoch 2025, by the European Commission, Joint Research Centre (JRC). Schiavina M., Freire S., Carioli A., MacManus K. (2023): *GHS-POP R2023A - GHS population grid multitemporal (1975-2030)*, [doi:10.2905/2FF68A52-5B5B-4A22-8F40-C41DA8332CFE](https://doi.org/10.2905/2FF68A52-5B5B-4A22-8F40-C41DA8332CFE). © European Union, [CC BY 4.0](https://creativecommons.org/licenses/by/4.0/). Changed: counts rounded and compressed, see [Docs/PEOPLE.md](../../Docs/PEOPLE.md).

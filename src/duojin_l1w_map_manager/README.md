# DuoJin L1W Map Manager

This package turns the legacy `map.pcd`, `map.pgm`, `map.yaml` and optional
`map.txt` output into an immutable, checksummed map bundle. A newly created
bundle is always a draft. It must be validated and explicitly approved before
it can become the active map for a site.

## Create a draft

```bash
ros2 run duojin_l1w_map_manager l1w-map-bundle create \
  --source ~/.jszr/map \
  --root ~/l1w-maps \
  --site factory-a \
  --map-id 20260725T120000Z \
  --calibration ~/zsibot_roamerx_lite/src/slam/src/config/config.yaml
```

The command atomically publishes:

```text
~/l1w-maps/factory-a/<map_id>/
├── manifest.yaml
├── localization/map.pcd
├── navigation/map.yaml
├── navigation/map.pgm
├── routes/route_graph.geojson
├── routes/mapping_trajectory.txt
├── calibration/sensors.yaml
├── keepouts/keepout_zones.geojson
└── preview/
```

## Review and activate

```bash
ros2 run duojin_l1w_map_manager l1w-map-bundle validate \
  ~/l1w-maps/factory-a/<map_id>

ros2 run duojin_l1w_map_manager l1w-map-bundle approve \
  ~/l1w-maps/factory-a/<map_id> \
  --reviewer operator-name

ros2 run duojin_l1w_map_manager l1w-map-bundle activate \
  ~/l1w-maps/factory-a/<map_id>
```

Activation is an atomic switch of the site's `current` symlink and rejects
draft, incomplete, modified or checksum-mismatched bundles. Approval records
an explicit reviewer and timestamp, but it is an operational audit gate rather
than a cryptographic signature; protect the map root with normal NX filesystem
permissions.

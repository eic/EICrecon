## ACTS flags


### Logging

There is no global `acts:` log level. Acts-based factories log through their own logger, set with
`<factory prefix>:LogLevel`, e.g. `-PCentralCKFTruthSeededTrajectories:LogLevel=debug`, or globally
with `-Peicrecon:LogLevel`.

### Material map

Material map in JSon format can be loaded with **acts:MaterialMap** flag:

```yaml
acts:MaterialMap=/path/to/file/material.cbp
```

The default value for MaterialMap `calibrations/materials-map.cbor`.
When EICRecon runs, DD4Hep downloads calibrations to the current running directory
including material map to `calibrations/materials-map.cbor`.

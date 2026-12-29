# Craftable Name Tag (datapack)

Server-side Minecraft 1.20.1 datapack (`pack_format` 15) that adds a shapeless
recipe for the vanilla name tag:

- 2x `minecraft:paper` + 1x `minecraft:string` -> 1x `minecraft:name_tag`

The recipe id is `craftable_nametag:name_tag`. It only adds a recipe, so it
coexists with vanilla and with `unlock_all_recipes_1.0.0.zip`.

## Files

- `pack.mcmeta`
- `data/craftable_nametag/recipes/name_tag.json`

## Build the zip

```powershell
python -c "import zipfile,pathlib; root=pathlib.Path('datapacks/craftable_nametag'); z=zipfile.ZipFile('datapacks/craftable_nametag.zip','w',zipfile.ZIP_DEFLATED); [z.write(p, p.relative_to(root)) for p in sorted(root.rglob('*')) if p.is_file() and p.name!='README.md']; z.close()"
```

Deploy `datapacks/craftable_nametag.zip` to the server
`world/datapacks/` folder and run `/reload` (or restart the server).

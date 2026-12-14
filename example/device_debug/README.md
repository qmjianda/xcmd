# Device-debug minimal profile

Small host-runnable profile for resource-constrained device debugging:

- core shell with 64-byte line, 4 history entries, ASCII only, small formatter
- VFS `/dev` + `/proc` only, no FatFS
- VFS basic commands (`ls/cd/pwd/cat/stat/mount/umount/df`)
- `md` / `hexdump` debug commands (`mw` disabled)
- 512-byte ring `log` command

Build and run:

```bash
make example-device-debug
./example/device_debug/xcmd_device_debug
```

Try:

```text
help
ls /dev
cat /proc/version
cat /proc/uptime
echo -n 1 > /dev/null
md 0x... 16
log
reboot
exit
```

For a real MCU, keep `example/device_debug/xcmd_confg.h` as the starting
profile and replace `port_get_char`/`port_put_char`, `/proc` entries and
`reboot` with platform implementations. Enable `XCMD_ENABLE_DEBUG_MEM_WRITE`
only for controlled board debugging.

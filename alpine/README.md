# Example on how to install sendspin-player-lite as an Alpine service

This steps allows to run `sendspin-player-lite` automatically on startup.

- Install the `sendspin-player-lite` executable in `/usr/local/bin`
- Edit the file `sendspin-player` to your liking (mostly `command_args`)
- Copy `sendspin-player` to `/etc/init.d/sendspin-player`
- Enable the service with
```bash
rc-update add sendspin-player default
```

To build the `sendspin-player-lite` executable on Docker host (i.e, your machine), see BUILD.md
# Getting started

Read `instruction.md` first: it describes your task.

`environment/` holds everything you work with. Its `Dockerfile` shows the setup it expects; to work in
that exact setup, build it and open a shell inside:

```
docker build -t kit-env environment
docker run -it --rm -p 127.0.0.1:3000:3000 kit-env bash
```

Run scripts with their interpreter (`sh run.sh`, `python play.py`), and don't re-save them with
Windows line endings.

## Services

This task comes with services. To work in the setup above with them running, use instead:

```
docker compose run --rm --build --service-ports main bash
```

Inside, they answer at the addresses the files give (`http://<service>:<port>`):

- `engine`: `http://engine:8080`

To reach them from your own machine instead, start them with `docker compose up --build -d`;
each then also answers at `http://localhost:<port>`.

## A UI

Anything you start inside on port 3000 (listening on `0.0.0.0`, not `localhost`) opens in
your browser at `http://localhost:3000`. If this task has a UI, `instruction.md` says how to start it.

## Your submission

Your submission is one JSON file, in the format `instruction.md` describes. Add a `"title"` to it
to tell your submissions apart (optional).

Upload it on your session page, up to 50 times. Each upload is
scored, and its score shows on the page.

## Cleaning up

When you're done, delete this folder and everything you made from it.
Remove the containers and images with `docker compose --profile main down --rmi all --volumes`.
If you built `kit-env`, remove it with `docker rmi kit-env`.

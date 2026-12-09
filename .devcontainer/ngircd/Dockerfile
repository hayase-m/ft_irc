FROM ubuntu:22.04

RUN apt-get update \
	&& DEBIAN_FRONTEND=noninteractive apt-get install -y --no-install-recommends ngircd \
	&& apt-get clean \
	&& rm -rf /var/lib/apt/lists/*

COPY ngircd.conf /etc/ngircd/ngircd.conf

USER irc
EXPOSE 6667
CMD ["ngircd", "--nodaemon", "--config", "/etc/ngircd/ngircd.conf"]

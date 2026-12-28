FROM python:3.13-alpine
RUN apk add --no-cache tzdata && adduser -D -u 1000 dusksync && install -d -o dusksync /data
COPY dusksync /app/dusksync
ENV PYTHONPATH=/app PYTHONDONTWRITEBYTECODE=1 PYTHONUNBUFFERED=1
USER dusksync
WORKDIR /data
VOLUME /data
EXPOSE 8090
HEALTHCHECK CMD wget -qO- http://127.0.0.1:8090/sync/health
ENTRYPOINT ["python3", "-m", "dusksync"]
CMD ["serve"]

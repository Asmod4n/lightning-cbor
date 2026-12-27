const sensor boiler{7, "boiler", {"cellar", "house 3"}};
std::vector<std::byte> message;
cbor::schema::encode(message, boiler);

sensor read;
cbor::schema::unverified_decode(message, read);
read.name

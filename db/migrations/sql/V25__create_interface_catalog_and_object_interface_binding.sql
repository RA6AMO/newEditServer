CREATE TABLE IF NOT EXISTS public.interface_catalog (
    -- id: первичный ключ записи интерфейса
    id BIGSERIAL PRIMARY KEY,
    -- name: человекочитаемое имя интерфейса
    name TEXT NOT NULL,
    -- description: свободное описание интерфейса
    description TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT interface_catalog_name_not_blank_chk
      CHECK (length(btrim(name)) > 0)
);

CREATE INDEX IF NOT EXISTS idx_interface_catalog_name
    ON public.interface_catalog (name);

CREATE INDEX IF NOT EXISTS idx_interface_catalog_soft_delete
    ON public.interface_catalog (is_deleted, deleted_at);

CREATE TABLE IF NOT EXISTS public.object_interface_binding (
    -- id: первичный ключ записи связи объекта и интерфейса
    id BIGSERIAL PRIMARY KEY,
    -- owner_global_id: global_id объекта-владельца из global_object_registry
    owner_global_id BIGINT NOT NULL,
    -- owner_object_type: тип объекта-владельца из global_object_registry
    owner_object_type TEXT NOT NULL,
    -- owner_name: человекочитаемое имя объекта-владельца из owner catalog
    owner_name TEXT NULL,
    -- interface_id: ссылка на интерфейс из interface_catalog
    interface_id BIGINT NOT NULL,
    -- interface_name: человекочитаемое имя интерфейса, синхронизируемое триггером
    interface_name TEXT NOT NULL,
    -- role: роль интерфейса на объекте (вход/выход)
    role TEXT NOT NULL,
    -- is_primary: основной интерфейс среди нескольких связей одной роли
    is_primary BOOLEAN NOT NULL DEFAULT true,
    -- notes: комментарий к связи
    notes TEXT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    -- временные метки
    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT object_interface_binding_owner_global_id_fk
      FOREIGN KEY (owner_global_id)
      REFERENCES public.global_object_registry(global_id)
      ON DELETE CASCADE,
    CONSTRAINT object_interface_binding_interface_id_fk
      FOREIGN KEY (interface_id)
      REFERENCES public.interface_catalog(id)
      ON DELETE RESTRICT,
    CONSTRAINT object_interface_binding_owner_object_type_chk
      CHECK (
        owner_object_type IN (
          'milling_tool',
          'special_milling_tool',
          'drilling_tool',
          'thread_milling_tool',
          'reamer_tool',
          'countersink_tool',
          'counterbore_tool',
          'tap_tool'
        )
      ),
    CONSTRAINT object_interface_binding_interface_name_not_blank_chk
      CHECK (length(btrim(interface_name)) > 0),
    CONSTRAINT object_interface_binding_role_chk
      CHECK (role IN ('in', 'out'))
);

CREATE UNIQUE INDEX IF NOT EXISTS ux_object_interface_binding_active
    ON public.object_interface_binding (
      owner_global_id,
      interface_id,
      role
    )
    WHERE is_deleted = false;

CREATE INDEX IF NOT EXISTS idx_object_interface_binding_owner_global_id
    ON public.object_interface_binding (owner_global_id);

CREATE INDEX IF NOT EXISTS idx_object_interface_binding_owner_object_type
    ON public.object_interface_binding (owner_object_type);

CREATE INDEX IF NOT EXISTS idx_object_interface_binding_owner_name
    ON public.object_interface_binding (owner_name);

CREATE INDEX IF NOT EXISTS idx_object_interface_binding_interface_id
    ON public.object_interface_binding (interface_id);

CREATE INDEX IF NOT EXISTS idx_object_interface_binding_interface_name
    ON public.object_interface_binding (interface_name);

CREATE INDEX IF NOT EXISTS idx_object_interface_binding_role_interface_id
    ON public.object_interface_binding (role, interface_id);

CREATE INDEX IF NOT EXISTS idx_object_interface_binding_soft_delete
    ON public.object_interface_binding (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.set_interface_catalog_updated_at()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  NEW.updated_at := now();
  RETURN NEW;
END;
$$;

CREATE OR REPLACE FUNCTION public.set_object_interface_binding_updated_at()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  NEW.updated_at := now();
  RETURN NEW;
END;
$$;

CREATE OR REPLACE FUNCTION public.sync_object_interface_binding_derived_fields()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
DECLARE
  v_owner_object_type TEXT;
  v_owner_object_id BIGINT;
  v_owner_table TEXT;
  v_owner_name TEXT;
  v_owner_deleted BOOLEAN;
  v_interface_name TEXT;
  v_interface_deleted BOOLEAN;
BEGIN
  SELECT gor.object_type, gor.object_id
    INTO v_owner_object_type, v_owner_object_id
    FROM public.global_object_registry gor
   WHERE gor.global_id = NEW.owner_global_id;

  IF v_owner_object_type IS NULL OR v_owner_object_id IS NULL THEN
    RAISE EXCEPTION 'owner_global_id % is not registered in global_object_registry', NEW.owner_global_id;
  END IF;

  v_owner_table := CASE v_owner_object_type
    WHEN 'milling_tool' THEN 'milling_tool_catalog'
    WHEN 'special_milling_tool' THEN 'special_milling_tool_catalog'
    WHEN 'drilling_tool' THEN 'drilling_tool_catalog'
    WHEN 'thread_milling_tool' THEN 'thread_milling_tool_catalog'
    WHEN 'reamer_tool' THEN 'reamer_tool_catalog'
    WHEN 'countersink_tool' THEN 'countersink_tool_catalog'
    WHEN 'counterbore_tool' THEN 'counterbore_tool_catalog'
    WHEN 'tap_tool' THEN 'tap_tool_catalog'
    ELSE NULL
  END;

  IF v_owner_table IS NULL THEN
    RAISE EXCEPTION 'owner_global_id % points to unsupported object_type %',
      NEW.owner_global_id,
      v_owner_object_type;
  END IF;

  EXECUTE format('SELECT name, is_deleted FROM public.%I WHERE id = $1', v_owner_table)
    INTO v_owner_name, v_owner_deleted
    USING v_owner_object_id;

  IF NOT FOUND THEN
    RAISE EXCEPTION 'owner_global_id % points to missing % row id=%',
      NEW.owner_global_id,
      v_owner_object_type,
      v_owner_object_id;
  END IF;

  IF v_owner_deleted = true THEN
    RAISE EXCEPTION 'owner_global_id % points to soft-deleted % row id=%',
      NEW.owner_global_id,
      v_owner_object_type,
      v_owner_object_id;
  END IF;

  SELECT i.name, i.is_deleted
    INTO v_interface_name, v_interface_deleted
    FROM public.interface_catalog i
   WHERE i.id = NEW.interface_id;

  IF NOT FOUND THEN
    RAISE EXCEPTION 'interface_id % does not exist in interface_catalog', NEW.interface_id;
  END IF;

  IF v_interface_deleted = true THEN
    RAISE EXCEPTION 'interface_id % is soft-deleted in interface_catalog', NEW.interface_id;
  END IF;

  NEW.owner_object_type := v_owner_object_type;
  NEW.owner_name := v_owner_name;
  NEW.interface_name := v_interface_name;
  RETURN NEW;
END;
$$;

CREATE OR REPLACE FUNCTION public.refresh_object_interface_binding_interface_name()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF NEW.name IS NOT DISTINCT FROM OLD.name THEN
    RETURN NEW;
  END IF;

  UPDATE public.object_interface_binding b
     SET interface_name = NEW.name
   WHERE b.interface_id = NEW.id
     AND b.interface_name IS DISTINCT FROM NEW.name;

  RETURN NEW;
END;
$$;

CREATE OR REPLACE FUNCTION public.is_object_interface_binding_owner_active(p_owner_global_id BIGINT)
RETURNS BOOLEAN
LANGUAGE plpgsql
AS $$
DECLARE
  v_owner_object_type TEXT;
  v_owner_object_id BIGINT;
  v_owner_table TEXT;
  v_owner_deleted BOOLEAN;
BEGIN
  SELECT gor.object_type, gor.object_id
    INTO v_owner_object_type, v_owner_object_id
    FROM public.global_object_registry gor
   WHERE gor.global_id = p_owner_global_id;

  IF v_owner_object_type IS NULL OR v_owner_object_id IS NULL THEN
    RETURN false;
  END IF;

  v_owner_table := CASE v_owner_object_type
    WHEN 'milling_tool' THEN 'milling_tool_catalog'
    WHEN 'special_milling_tool' THEN 'special_milling_tool_catalog'
    WHEN 'drilling_tool' THEN 'drilling_tool_catalog'
    WHEN 'thread_milling_tool' THEN 'thread_milling_tool_catalog'
    WHEN 'reamer_tool' THEN 'reamer_tool_catalog'
    WHEN 'countersink_tool' THEN 'countersink_tool_catalog'
    WHEN 'counterbore_tool' THEN 'counterbore_tool_catalog'
    WHEN 'tap_tool' THEN 'tap_tool_catalog'
    ELSE NULL
  END;

  IF v_owner_table IS NULL THEN
    RETURN false;
  END IF;

  EXECUTE format('SELECT is_deleted FROM public.%I WHERE id = $1', v_owner_table)
    INTO v_owner_deleted
    USING v_owner_object_id;

  IF NOT FOUND THEN
    RETURN false;
  END IF;

  RETURN coalesce(v_owner_deleted, true) = false;
END;
$$;

CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_iface_to_oib()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.object_interface_binding b
       SET is_deleted = true,
           deleted_at = now()
     WHERE b.interface_id = NEW.id
       AND (b.is_deleted IS DISTINCT FROM true OR b.deleted_at IS NULL);
  ELSE
    UPDATE public.object_interface_binding b
       SET is_deleted = false,
           deleted_at = NULL
     WHERE b.interface_id = NEW.id
       AND public.is_object_interface_binding_owner_active(b.owner_global_id)
       AND (b.is_deleted IS DISTINCT FROM false OR b.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_oib()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
DECLARE
  v_owner_object_type TEXT;
  v_owner_object_id BIGINT;
  v_owner_table TEXT;
  v_owner_deleted BOOLEAN;
  v_interface_deleted BOOLEAN;
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    SELECT gor.object_type, gor.object_id
      INTO v_owner_object_type, v_owner_object_id
      FROM public.global_object_registry gor
     WHERE gor.global_id = NEW.owner_global_id;

    IF v_owner_object_type IS NULL OR v_owner_object_id IS NULL THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: owner_global_id % is not registered. Restore owner first.',
        NEW.owner_global_id;
    END IF;

    v_owner_table := CASE v_owner_object_type
      WHEN 'milling_tool' THEN 'milling_tool_catalog'
      WHEN 'special_milling_tool' THEN 'special_milling_tool_catalog'
      WHEN 'drilling_tool' THEN 'drilling_tool_catalog'
      WHEN 'thread_milling_tool' THEN 'thread_milling_tool_catalog'
      WHEN 'reamer_tool' THEN 'reamer_tool_catalog'
      WHEN 'countersink_tool' THEN 'countersink_tool_catalog'
      WHEN 'counterbore_tool' THEN 'counterbore_tool_catalog'
      WHEN 'tap_tool' THEN 'tap_tool_catalog'
      ELSE NULL
    END;

    IF v_owner_table IS NULL THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: owner_global_id % points to unsupported object_type %.',
        NEW.owner_global_id,
        v_owner_object_type;
    END IF;

    EXECUTE format('SELECT is_deleted FROM public.%I WHERE id = $1', v_owner_table)
      INTO v_owner_deleted
      USING v_owner_object_id;

    IF NOT FOUND THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: parent % row id=% is missing. Restore parent first.',
        v_owner_object_type,
        v_owner_object_id;
    END IF;

    IF v_owner_deleted = true THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: parent % row id=% is soft-deleted. Restore parent first.',
        v_owner_object_type,
        v_owner_object_id;
    END IF;

    SELECT i.is_deleted
      INTO v_interface_deleted
      FROM public.interface_catalog i
     WHERE i.id = NEW.interface_id;

    IF NOT FOUND THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: parent interface_catalog(id=%) is missing. Restore parent first.',
        NEW.interface_id;
    END IF;

    IF v_interface_deleted = true THEN
      RAISE EXCEPTION 'Cannot restore object_interface_binding: parent interface_catalog(id=%) is soft-deleted. Restore parent first.',
        NEW.interface_id;
    END IF;
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_set_interface_catalog_updated_at ON public.interface_catalog;

CREATE TRIGGER trg_set_interface_catalog_updated_at
BEFORE UPDATE ON public.interface_catalog
FOR EACH ROW
EXECUTE FUNCTION public.set_interface_catalog_updated_at();

DROP TRIGGER IF EXISTS trg_set_object_interface_binding_updated_at ON public.object_interface_binding;

CREATE TRIGGER trg_set_object_interface_binding_updated_at
BEFORE UPDATE ON public.object_interface_binding
FOR EACH ROW
EXECUTE FUNCTION public.set_object_interface_binding_updated_at();

DROP TRIGGER IF EXISTS trg_sync_object_interface_binding_derived_fields ON public.object_interface_binding;

CREATE TRIGGER trg_sync_object_interface_binding_derived_fields
BEFORE INSERT OR UPDATE OF owner_global_id, interface_id
ON public.object_interface_binding
FOR EACH ROW
EXECUTE FUNCTION public.sync_object_interface_binding_derived_fields();

DROP TRIGGER IF EXISTS trg_refresh_object_interface_binding_interface_name ON public.interface_catalog;

CREATE TRIGGER trg_refresh_object_interface_binding_interface_name
AFTER UPDATE OF name ON public.interface_catalog
FOR EACH ROW
EXECUTE FUNCTION public.refresh_object_interface_binding_interface_name();

DROP TRIGGER IF EXISTS trg_cascade_oib_from_iface
  ON public.interface_catalog;

CREATE TRIGGER trg_cascade_oib_from_iface
AFTER UPDATE OF is_deleted, deleted_at ON public.interface_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_iface_to_oib();

DROP TRIGGER IF EXISTS trg_prevent_restore_parent_deleted_oib
  ON public.object_interface_binding;

CREATE TRIGGER trg_prevent_restore_parent_deleted_oib
BEFORE UPDATE OF is_deleted, deleted_at ON public.object_interface_binding
FOR EACH ROW
EXECUTE FUNCTION public.prevent_restore_when_parent_deleted_oib();

DROP FUNCTION IF EXISTS public.find_directly_compatible_objects(BIGINT, TEXT, TEXT);

CREATE OR REPLACE FUNCTION public.find_directly_compatible_objects(
  p_source_global_id BIGINT,
  p_source_role TEXT DEFAULT 'out',
  p_target_role TEXT DEFAULT 'in'
)
RETURNS TABLE (
  source_global_id BIGINT,
  source_binding_id BIGINT,
  matched_interface_id BIGINT,
  matched_interface_name TEXT,
  compatible_global_id BIGINT,
  compatible_binding_id BIGINT,
  compatible_role TEXT
)
LANGUAGE sql
AS $$
  SELECT
    src.owner_global_id AS source_global_id,
    src.id AS source_binding_id,
    src.interface_id AS matched_interface_id,
    src.interface_name AS matched_interface_name,
    dst.owner_global_id AS compatible_global_id,
    dst.id AS compatible_binding_id,
    dst.role AS compatible_role
  FROM public.object_interface_binding src
  JOIN public.object_interface_binding dst
    ON dst.interface_id = src.interface_id
   AND dst.role = p_target_role
   AND dst.owner_global_id <> src.owner_global_id
   AND dst.is_deleted = false
  WHERE src.owner_global_id = p_source_global_id
    AND src.role = p_source_role
    AND src.is_deleted = false
  ORDER BY dst.owner_global_id, dst.id;
$$;

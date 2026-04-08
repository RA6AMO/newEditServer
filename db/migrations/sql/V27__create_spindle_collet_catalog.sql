CREATE TABLE IF NOT EXISTS public.spindle_collet_catalog (
    -- id: первичный ключ записи (идентификатор модели/типоразмера цанги)
    id BIGSERIAL PRIMARY KEY,
    -- global_id: глобальный идентификатор записи из реестра
    global_id BIGINT NOT NULL,
    -- name: человекочитаемое наименование оснастки
    name TEXT NULL,

    -- child_type_id: идентификатор дочернего logical child-узла, используемого сервером и фронтом
    child_type_id BIGINT NULL,
    -- collet_type: доменный код или алиас типа цанги
    collet_type TEXT NOT NULL,
    -- manufacturer_code: артикул/код производителя
    manufacturer_code TEXT NULL,
    -- brand_id: производитель/бренд
    brand_id BIGINT NULL,

    -- coolant_through: признак подачи СОЖ через цангу
    coolant_through BOOLEAN NULL,

    -- Базовая геометрия
    overall_length_mm NUMERIC(10, 3) NULL,
    body_diameter_mm NUMERIC(10, 3) NULL,
    clamping_length_mm NUMERIC(10, 3) NULL,

    -- Параметры зажима
    nominal_clamping_diameter_mm NUMERIC(10, 3) NULL,
    clamping_diameter_min_mm NUMERIC(10, 3) NULL,
    clamping_diameter_max_mm NUMERIC(10, 3) NULL,
    collapse_range_mm NUMERIC(10, 3) NULL,

    -- Child-specific union-поля
    collet_series TEXT NULL,
    sealing_capable BOOLEAN NULL,
    tap_square_size_mm NUMERIC(10, 3) NULL,

    -- Складской учет и заметки
    qty_on_stock INTEGER NULL,
    qty_in_use INTEGER NULL,
    notes TEXT NULL,

    -- image_main: ID изображения (строки) в public.spindle_collet_images, связанного со слотом 'image_main'
    image_main BIGINT NULL,

    -- soft delete
    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    CONSTRAINT spindle_collet_catalog_qty_on_stock_nonnegative_chk
      CHECK (qty_on_stock IS NULL OR qty_on_stock >= 0),
    CONSTRAINT spindle_collet_catalog_qty_in_use_nonnegative_chk
      CHECK (qty_in_use IS NULL OR qty_in_use >= 0),
    CONSTRAINT spindle_collet_catalog_overall_length_positive_chk
      CHECK (overall_length_mm IS NULL OR overall_length_mm > 0),
    CONSTRAINT spindle_collet_catalog_body_diameter_positive_chk
      CHECK (body_diameter_mm IS NULL OR body_diameter_mm > 0),
    CONSTRAINT spindle_collet_catalog_clamping_length_positive_chk
      CHECK (clamping_length_mm IS NULL OR clamping_length_mm > 0),
    CONSTRAINT spindle_collet_catalog_nominal_clamping_diameter_positive_chk
      CHECK (nominal_clamping_diameter_mm IS NULL OR nominal_clamping_diameter_mm > 0),
    CONSTRAINT spindle_collet_catalog_clamping_diameter_min_positive_chk
      CHECK (clamping_diameter_min_mm IS NULL OR clamping_diameter_min_mm > 0),
    CONSTRAINT spindle_collet_catalog_clamping_diameter_max_positive_chk
      CHECK (clamping_diameter_max_mm IS NULL OR clamping_diameter_max_mm > 0),
    CONSTRAINT spindle_collet_catalog_clamping_diameter_range_chk
      CHECK (
        clamping_diameter_min_mm IS NULL OR
        clamping_diameter_max_mm IS NULL OR
        clamping_diameter_max_mm >= clamping_diameter_min_mm
      ),
    CONSTRAINT spindle_collet_catalog_collapse_range_nonnegative_chk
      CHECK (collapse_range_mm IS NULL OR collapse_range_mm >= 0),
    CONSTRAINT spindle_collet_catalog_tap_square_size_positive_chk
      CHECK (tap_square_size_mm IS NULL OR tap_square_size_mm > 0),
    CONSTRAINT spindle_collet_catalog_global_id_uniq UNIQUE (global_id),
    CONSTRAINT spindle_collet_catalog_global_id_fk
      FOREIGN KEY (global_id)
      REFERENCES public.global_object_registry(global_id),
    CONSTRAINT spindle_collet_catalog_collet_type_chk
      CHECK (
        collet_type IN (
          'er_collet',
          'ER Collets', 'er collets',
          'ER Collet', 'er collet',
          'ER-цанги', 'er-цанги',
          'ER цанги', 'er цанги',
          'ER цанга', 'er цанга',
          'sealed_er_collet',
          'Sealed ER Collets', 'sealed er collets',
          'Sealed ER Collet', 'sealed er collet',
          'Герметичные ER цанги', 'герметичные er цанги',
          'Герметичная ER цанга', 'герметичная er цанга',
          'tap_collet',
          'Tap Collets', 'tap collets',
          'Tap Collet', 'tap collet',
          'Tapping Collets', 'tapping collets',
          'Tapping Collet', 'tapping collet',
          'Цанги для метчиков', 'цанги для метчиков',
          'Цанга для метчика', 'цанга для метчика'
        )
      )
);

CREATE INDEX IF NOT EXISTS idx_spindle_collet_catalog_name
    ON public.spindle_collet_catalog (name);

CREATE INDEX IF NOT EXISTS idx_spindle_collet_catalog_name_fts
    ON public.spindle_collet_catalog
    USING GIN (
      (to_tsvector('russian', coalesce(name, '')) ||
       to_tsvector('english', coalesce(name, '')))
    );

CREATE INDEX IF NOT EXISTS idx_spindle_collet_catalog_child_type_id
    ON public.spindle_collet_catalog (child_type_id);

CREATE INDEX IF NOT EXISTS idx_spindle_collet_catalog_brand_id
    ON public.spindle_collet_catalog (brand_id);

CREATE INDEX IF NOT EXISTS idx_spindle_collet_catalog_collet_type
    ON public.spindle_collet_catalog (collet_type);

CREATE INDEX IF NOT EXISTS idx_spindle_collet_catalog_manufacturer_code
    ON public.spindle_collet_catalog (manufacturer_code);

CREATE INDEX IF NOT EXISTS idx_spindle_collet_catalog_collet_series
    ON public.spindle_collet_catalog (collet_series);

CREATE INDEX IF NOT EXISTS idx_spindle_collet_catalog_soft_delete
    ON public.spindle_collet_catalog (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_spindle_collet_catalog_to_registry()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.id IS NULL) THEN
      NEW.id := nextval('public.spindle_collet_catalog_id_seq');
    END IF;

    IF (NEW.global_id IS NULL) THEN
      INSERT INTO public.global_object_registry (object_type, object_id)
      VALUES ('spindle_collet', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    ELSE
      INSERT INTO public.global_object_registry (global_id, object_type, object_id)
      VALUES (NEW.global_id, 'spindle_collet', NEW.id)
      RETURNING global_id INTO NEW.global_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    DELETE FROM public.global_object_registry
     WHERE object_type = 'spindle_collet'
       AND object_id = OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_spindle_collet_catalog_to_registry ON public.spindle_collet_catalog;
DROP TRIGGER IF EXISTS trg_sync_spindle_collet_catalog_to_registry_insert ON public.spindle_collet_catalog;
DROP TRIGGER IF EXISTS trg_sync_spindle_collet_catalog_to_registry_delete ON public.spindle_collet_catalog;

CREATE TRIGGER trg_sync_spindle_collet_catalog_to_registry_insert
BEFORE INSERT ON public.spindle_collet_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_spindle_collet_catalog_to_registry();

CREATE TRIGGER trg_sync_spindle_collet_catalog_to_registry_delete
AFTER DELETE ON public.spindle_collet_catalog
FOR EACH ROW
EXECUTE FUNCTION public.sync_spindle_collet_catalog_to_registry();

CREATE TABLE IF NOT EXISTS public.spindle_collet_images (
    id BIGSERIAL PRIMARY KEY,

    -- tool_id: ссылка на запись из spindle_collet_catalog
    tool_id BIGINT NOT NULL REFERENCES public.spindle_collet_catalog(id) ON DELETE RESTRICT,
    slot TEXT NOT NULL,

    big_bucket TEXT NULL,
    big_object_key TEXT NULL,
    big_mime_type TEXT NULL,
    big_size_bytes BIGINT NULL,

    small_bucket TEXT NULL,
    small_object_key TEXT NULL,
    small_mime_type TEXT NULL,
    small_size_bytes BIGINT NULL,

    is_deleted BOOLEAN NOT NULL DEFAULT false,
    deleted_at TIMESTAMPTZ NULL,

    created_at TIMESTAMPTZ NOT NULL DEFAULT now(),
    updated_at TIMESTAMPTZ NOT NULL DEFAULT now(),

    CONSTRAINT spindle_collet_images_slot_allowed_chk
      CHECK (slot IN ('image_main'))
);

CREATE UNIQUE INDEX IF NOT EXISTS ux_spindle_collet_images_tool_slot_active
    ON public.spindle_collet_images (tool_id, slot)
    WHERE is_deleted = false;

ALTER TABLE public.spindle_collet_catalog
  DROP CONSTRAINT IF EXISTS spindle_collet_catalog_image_main_fk;

ALTER TABLE public.spindle_collet_catalog
  ADD CONSTRAINT spindle_collet_catalog_image_main_fk
  FOREIGN KEY (image_main)
  REFERENCES public.spindle_collet_images(id)
  ON DELETE SET NULL;

CREATE INDEX IF NOT EXISTS idx_spindle_collet_images_tool_id
    ON public.spindle_collet_images (tool_id);

CREATE INDEX IF NOT EXISTS idx_spindle_collet_images_tool_id_slot
    ON public.spindle_collet_images (tool_id, slot);

CREATE INDEX IF NOT EXISTS idx_spindle_collet_images_soft_delete
    ON public.spindle_collet_images (is_deleted, deleted_at);

CREATE OR REPLACE FUNCTION public.sync_spindle_collet_images_to_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (TG_OP = 'INSERT') THEN
    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.spindle_collet_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;
    RETURN NEW;
  END IF;

  IF (TG_OP = 'UPDATE') THEN
    IF (NEW.tool_id <> OLD.tool_id) OR (NEW.slot <> OLD.slot) OR (NEW.is_deleted <> OLD.is_deleted) THEN
      EXECUTE format('UPDATE public.spindle_collet_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
        USING OLD.tool_id, OLD.id;
    END IF;

    IF (NEW.is_deleted = false) THEN
      EXECUTE format('UPDATE public.spindle_collet_catalog SET %I = $1 WHERE id = $2', NEW.slot)
        USING NEW.id, NEW.tool_id;
    END IF;

    RETURN NEW;
  END IF;

  IF (TG_OP = 'DELETE') THEN
    EXECUTE format('UPDATE public.spindle_collet_catalog SET %I = NULL WHERE id = $1 AND %I = $2', OLD.slot, OLD.slot)
      USING OLD.tool_id, OLD.id;
    RETURN OLD;
  END IF;

  RETURN NULL;
END;
$$;

DROP TRIGGER IF EXISTS trg_sync_spindle_collet_images_to_catalog ON public.spindle_collet_images;

CREATE TRIGGER trg_sync_spindle_collet_images_to_catalog
AFTER INSERT OR UPDATE OR DELETE ON public.spindle_collet_images
FOR EACH ROW
EXECUTE FUNCTION public.sync_spindle_collet_images_to_catalog();

CREATE OR REPLACE FUNCTION public.prevent_restore_when_parent_deleted_spindle_collet_images()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF NEW.is_deleted = false AND (OLD.is_deleted = true OR OLD.deleted_at IS NOT NULL) THEN
    IF EXISTS (
      SELECT 1 FROM public.spindle_collet_catalog t
      WHERE t.id = NEW.tool_id AND t.is_deleted = true
    ) THEN
      RAISE EXCEPTION 'Cannot restore spindle_collet_images: parent spindle_collet_catalog(id=%) is soft-deleted. Restore parent first.', NEW.tool_id;
    END IF;
  END IF;
  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_prevent_restore_spindle_collet_images ON public.spindle_collet_images;

CREATE TRIGGER trg_prevent_restore_spindle_collet_images
BEFORE UPDATE OF is_deleted, deleted_at ON public.spindle_collet_images
FOR EACH ROW
EXECUTE FUNCTION public.prevent_restore_when_parent_deleted_spindle_collet_images();

CREATE OR REPLACE FUNCTION public.cascade_soft_delete_from_spindle_collet_catalog()
RETURNS TRIGGER
LANGUAGE plpgsql
AS $$
BEGIN
  IF (NEW.is_deleted IS NOT DISTINCT FROM OLD.is_deleted)
     AND (NEW.deleted_at IS NOT DISTINCT FROM OLD.deleted_at) THEN
    RETURN NEW;
  END IF;

  IF NEW.is_deleted = true THEN
    UPDATE public.spindle_collet_images i
       SET is_deleted = true,
           deleted_at = now()
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM true OR i.deleted_at IS NULL);
  ELSE
    UPDATE public.spindle_collet_images i
       SET is_deleted = false,
           deleted_at = NULL
     WHERE i.tool_id = NEW.id
       AND (i.is_deleted IS DISTINCT FROM false OR i.deleted_at IS NOT NULL);
  END IF;

  RETURN NEW;
END;
$$;

DROP TRIGGER IF EXISTS trg_cascade_soft_delete_from_spindle_collet_catalog ON public.spindle_collet_catalog;

CREATE TRIGGER trg_cascade_soft_delete_from_spindle_collet_catalog
AFTER UPDATE OF is_deleted, deleted_at ON public.spindle_collet_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_spindle_collet_catalog();

DROP TRIGGER IF EXISTS trg_refresh_oib_owner_from_stcollet
  ON public.spindle_collet_catalog;

CREATE TRIGGER trg_refresh_oib_owner_from_stcollet
AFTER UPDATE OF name ON public.spindle_collet_catalog
FOR EACH ROW
EXECUTE FUNCTION public.refresh_oib_owner_fields_from_catalog('spindle_collet');

DROP TRIGGER IF EXISTS trg_cascade_oib_from_stcollet
  ON public.spindle_collet_catalog;

CREATE TRIGGER trg_cascade_oib_from_stcollet
AFTER UPDATE OF is_deleted, deleted_at ON public.spindle_collet_catalog
FOR EACH ROW
EXECUTE FUNCTION public.cascade_soft_delete_from_owner_to_oib();

ALTER TABLE public.object_interface_binding
  DROP CONSTRAINT IF EXISTS object_interface_binding_owner_object_type_chk;

ALTER TABLE public.object_interface_binding
  ADD CONSTRAINT object_interface_binding_owner_object_type_chk
  CHECK (
    owner_object_type IN (
      'milling_tool',
      'special_milling_tool',
      'drilling_tool',
      'thread_milling_tool',
      'reamer_tool',
      'countersink_tool',
      'counterbore_tool',
      'tap_tool',
      'spindle_tool_holder',
      'spindle_collet'
    )
  );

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
    WHEN 'spindle_tool_holder' THEN 'spindle_tool_holder_catalog'
    WHEN 'spindle_collet' THEN 'spindle_collet_catalog'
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
    WHEN 'spindle_tool_holder' THEN 'spindle_tool_holder_catalog'
    WHEN 'spindle_collet' THEN 'spindle_collet_catalog'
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
      WHEN 'spindle_tool_holder' THEN 'spindle_tool_holder_catalog'
      WHEN 'spindle_collet' THEN 'spindle_collet_catalog'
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
